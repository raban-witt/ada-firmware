#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>

#include <esp_app_desc.h>
#include <esp_http_server.h>
#include <esp_now.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "board.hpp"
#include "espnow.hpp"
#include "maintenance/http.hpp"
#include "password.local.hpp"
#include "probe.hpp"
#include "protocol/response.hpp"
#include "queue.hpp"

namespace {

static_assert(sizeof(kPassword) == 33);
static_assert(athom::PulseProfile::kDutyLimit == 32);

constexpr std::int64_t kRadioWindowUs{20'000'000};
constexpr std::int64_t kCooldownUs{2'000'000};
constexpr std::uint64_t kTimeoutUs{1'000'000};

struct Reception {
  espnow::ReceivedPacket packet;
  std::int64_t time;
};

esp_raii::Queue<Reception, 8> packets;
esp_timer_handle_t cutoff{};
bool can_return{};
bool ready{};
bool radio_ready{};

// Select the known migration app before starting Wi-Fi or touching any pins.
[[nodiscard]] bool PrepareReturn() {
  const auto* running{esp_ota_get_running_partition()};
  const auto* next{esp_ota_get_next_update_partition(nullptr)};
  esp_app_desc_t app{};
  if (!running || !next || esp_ota_get_app_partition_count() != 2 ||
      running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 ||
      running->address != 0x10000 || running->size != 0x180000 ||
      next->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1 ||
      next->address != 0x190000 || next->size != 0x180000 ||
      esp_ota_get_partition_description(next, &app) != ESP_OK ||
      std::strncmp(
        app.project_name, "ada_migration", sizeof(app.project_name)
      ) != 0) {
    return false;
  }
  if (esp_ota_set_boot_partition(next) != ESP_OK) {
    return false;
  }
  const auto* boot{esp_ota_get_boot_partition()};
  return boot && boot->address == next->address;
}

void Receive(
  const esp_now_recv_info_t* info,
  const std::uint8_t* data,
  int len
) noexcept {
  const auto received_at{esp_timer_get_time()};
  const auto packet{espnow::ReceivedPacketView::Create(info, data, len)};

  if (!packet ||
      !std::ranges::equal(packet->destination(), espnow::kBroadcastMac)) {
    return;
  }

  Reception event{.packet = {}, .time = received_at};
  packet->CopyTo(event.packet);
  (void)packets.Send(event);
}

[[nodiscard]] bool Reply(const espnow::MacAddress& source) {
  if (!esp_now_is_peer_exist(source.data())) {
    esp_now_peer_info_t peer{};
    peer.ifidx = WIFI_IF_AP;
    std::ranges::copy(source, peer.peer_addr);
    if (esp_now_add_peer(&peer) != ESP_OK) {
      return false;
    }
  }
  const auto reply{protocol::EncodeResponse(
    probe::kPingId, protocol::CommandId::ResponseOk
  )};
  return esp_now_send(source.data(), reply.data(), reply.size()) == ESP_OK;
}

// Called only by the single HTTP server task, with all outputs off.
[[nodiscard]] bool WaitForController() {
  const auto start{esp_timer_get_time()};
  std::optional<espnow::MacAddress> sender;
  while (esp_timer_get_time() - start < kRadioWindowUs) {
    Reception event{};
    if (!packets.Receive(event, pdMS_TO_TICKS(50)) || event.time < start) {
      continue;
    }
    const auto& packet{event.packet};
    const auto command{probe::Decode(packet.payload())};
    if (!sender && command == probe::Event::Ping && Reply(packet.source)) {
      sender = packet.source;
    } else if (command == probe::Event::Red && sender == packet.source) {
      return esp_timer_get_time() - start < kRadioWindowUs;
    }
  }
  return false;
}

esp_err_t Reject(httpd_req_t* request, const char* message) {
  httpd_resp_set_status(request, "409 Conflict");
  return httpd_resp_sendstr(request, message);
}

esp_err_t Info(httpd_req_t* request) {
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  httpd_resp_set_type(request, "text/plain");
  if (!ready) {
    return httpd_resp_sendstr(
      request,
      can_return ? "LOCKED: cutoff unavailable, next: ada_migration.\n"
                 : "LOCKED: migration boot target unconfirmed.\n"
    );
  }
  return httpd_resp_sendstr(
    request,
    radio_ready ? "ada_athom_test READY, next: ada_migration, radio: on\n"
                : "ada_athom_test READY, next: ada_migration, radio: off\n"
  );
}

esp_err_t Test(httpd_req_t* request) {
  static bool initialized{};
  static std::int64_t available{};
  char action[32]{};
  if (!can_return || request->content_len != 0 ||
      httpd_req_get_hdr_value_str(
        request, "X-ADA-Action", action, sizeof(action)
      ) != ESP_OK) {
    return Reject(request, "Test locked or missing action.\n");
  }
  const std::string_view name{action};
  if (name == "return") {
    httpd_resp_sendstr(request, "Restarting into migration.\n");
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
  }
  if (!ready) {
    return Reject(request, "Cutoff unavailable. No pulse.\n");
  }
  if (esp_timer_get_time() < available) {
    return Reject(request, "Wait two seconds between pulses.\n");
  }

  const bool radio{name == "radio"};
  if (radio && (!radio_ready || !WaitForController())) {
    return Reject(request, "No matching PING and LIGHT_SET. No pulse.\n");
  }
  const auto state{probe::PulseState(radio ? "red" : name)};
  if (!state || !probe::IsSinglePulse(*state)) {
    return Reject(request, "Invalid single-channel test.\n");
  }

  // No network access between enabling the watchdog and switching off.
  if (esp_timer_start_once(cutoff, kTimeoutUs) != ESP_OK) {
    return Reject(request, "Cutoff unavailable. No pulse.\n");
  }
  if (!initialized) {
    if (board::LightDriver::Init() != ESP_OK) {
      esp_restart();
    }
    initialized = true;
  }
  if (board::LightDriver::Write(*state) != ESP_OK) {
    esp_restart();
  }
  vTaskDelay(pdMS_TO_TICKS(500));
  if (board::LightDriver::Write({}) != ESP_OK ||
      esp_timer_stop(cutoff) != ESP_OK) {
    esp_restart();
  }
  available = esp_timer_get_time() + kCooldownUs;
  return httpd_resp_sendstr(request, "Pulse complete. Outputs off.\n");
}

[[nodiscard]] bool StartServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.stack_size = 8192;
  httpd_handle_t server{};
  if (httpd_start(&server, &config) != ESP_OK) {
    return false;
  }
  constexpr std::array routes{
    httpd_uri_t{
      .uri = "/info",
      .method = HTTP_GET,
      .handler = Info,
      .user_ctx = nullptr,
    },
    httpd_uri_t{
      .uri = "/test",
      .method = HTTP_POST,
      .handler = Test,
      .user_ctx = nullptr,
    },
  };
  for (const auto& route : routes) {
    if (httpd_register_uri_handler(server, &route) != ESP_OK) {
      httpd_stop(server);
      return false;
    }
  }
  return true;
}

}  // namespace

extern "C" void app_main() {
  can_return = PrepareReturn();
  if (maintenance::StartAccessPoint(kPassword, espnow::kChannel) != ESP_OK) {
    if (can_return) {
      esp_restart();
    }
    return;
  }
  esp_timer_create_args_t timer{};
  timer.callback = [](void*) { esp_restart(); };
  timer.name = "pulse_cutoff";
  ready = can_return && esp_timer_create(&timer, &cutoff) == ESP_OK;
  if (ready) {
    radio_ready = packets.Init() == ESP_OK && esp_now_init() == ESP_OK &&
                  esp_now_register_recv_cb(Receive) == ESP_OK;
  }
  if (!StartServer() && can_return) {
    esp_restart();
  }
}
