#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

#include <esp_err.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>
#include <unistd.h>

#include "athom_test.hpp"
#include "espnow.hpp"
#include "queue.hpp"

namespace {

using athom_test::Action;

constexpr char kTag[]{"AthomTest"};
using Address = espnow::MacAddress;

struct Reply {
  Address source;
  protocol::PacketId id;
};

esp_raii::Queue<Reply, 8> replies;
esp_raii::Queue<bool, 1> sent;

Address target{};
bool paired{};
bool fault{};
protocol::PacketId packet_id{0xAC00};
std::int64_t available{};

void OnSent(const esp_now_send_info_t*, esp_now_send_status_t status) noexcept {
  (void)sent.Send(status == ESP_NOW_SEND_SUCCESS);
}

void OnReceive(
  const esp_now_recv_info_t* info, const std::uint8_t* data, int length
) noexcept {
  espnow::ReceivedPacket packet{};
  if (!espnow::CopyReceivedPacket(info, data, length, packet) ||
      packet.size != protocol::kHeaderLength) {
    return;
  }
  const auto header{
    protocol::DecodeHeader(packet.payload().first<protocol::kHeaderLength>())
  };
  if (header && header->command_id == protocol::CommandId::ResponseOk) {
    (void)replies.Send({packet.source, header->packet_id});
  }
}

template <protocol::Command T>
[[nodiscard]] bool Send(const Address& address, const T& command) {
  std::array<std::uint8_t, espnow::kMaxPayloadSize> buffer{};
  const auto size{
    protocol::EncodePacket(buffer, ++packet_id, protocol::kNoGroup, command)
  };
  if (esp_now_send(address.data(), buffer.data(), size) != ESP_OK) {
    ESP_LOGE(kTag, "Cannot send packet");
    return false;
  }
  bool ok{};
  if (!sent.Receive(ok, pdMS_TO_TICKS(1000))) {
    // A late callback cannot be assigned to a subsequent command.
    fault = true;
    ESP_LOGE(kTag, "Missing send callback. Reset S3.");
    return false;
  }
  if (!ok) {
    ESP_LOGE(kTag, "Transmission failed");
  }
  return ok;
}

void Ping() {
  if (paired) {
    if (esp_now_del_peer(target.data()) != ESP_OK) {
      paired = false;
      fault = true;
      ESP_LOGE(kTag, "Cannot remove peer. Reset S3.");
      return;
    }
    paired = false;
  }
  if (!Send(espnow::kBroadcastMac, protocol::Ping{})) {
    return;
  }
  vTaskDelay(pdMS_TO_TICKS(600));
  Reply reply{};
  bool found{};
  for (unsigned i{}; i < 8 && replies.Receive(reply, 0); ++i) {
    if (reply.id != packet_id) {
      continue;
    }
    if (found && reply.source != target) {
      ESP_LOGE(kTag, "Multiple receivers. No target selected.");
      return;
    }
    target = reply.source;
    found = true;
  }
  if (!found) {
    ESP_LOGW(kTag, "No PING reply. Light commands locked.");
    return;
  }
  esp_now_peer_info_t peer{};
  peer.ifidx = WIFI_IF_STA;
  std::ranges::copy(target, peer.peer_addr);
  paired = esp_now_add_peer(&peer) == ESP_OK;
  if (!paired) {
    ESP_LOGE(kTag, "Cannot register target");
    return;
  }
  ESP_LOGI(
    kTag,
    "PING OK. Compare AP suffix %02X%02X%02X before sending light commands.",
    static_cast<unsigned>(target[3]),
    static_cast<unsigned>(target[4]),
    static_cast<unsigned>(target[5])
  );
}

void Run(Action action) {
  if (fault || action == Action::Invalid) {
    ESP_LOGW(kTag, "Invalid command or fault");
    return;
  }
  if (action == Action::Ping) {
    Ping();
    return;
  }
  if (!paired || esp_timer_get_time() < available) {
    ESP_LOGW(kTag, "PING required or cooldown active");
    return;
  }

  available = esp_timer_get_time() + athom_test::kCooldownUs;
  if (!Send(target, athom_test::kFade)) {
    return;
  }
  ESP_LOGI(kTag, "FADE_FROM_TO sent");
  if (action == Action::Fade) {
    return;
  }
  vTaskDelay(pdMS_TO_TICKS(athom_test::kFollowUpMs));
  if (action == Action::Cut) {
    if (Send(target, athom_test::kOff)) {
      ESP_LOGI(kTag, "SET off sent");
    }
  } else if (Send(target, athom_test::kShorten)) {
    ESP_LOGI(kTag, "FADE_TO off sent");
  }
}

}  // namespace

extern "C" void app_main() {
  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(esp_netif_init());
  espnow::InitWifi();
  espnow::InitEspNow();
  replies.Init();
  sent.Init();
  ESP_ERROR_CHECK(esp_now_register_send_cb(OnSent));
  ESP_ERROR_CHECK(esp_now_register_recv_cb(OnReceive));

  ESP_LOGI(kTag, "Ready. Type ping, fade, cut or to, then Enter.");
  std::array<char, 12> line{};
  std::size_t size{};
  while (true) {
    char c{};
    if (read(STDIN_FILENO, &c, 1) != 1) {
      vTaskDelay(pdMS_TO_TICKS(20) + 1);
      continue;
    }
    if (c == '\r' || c == '\n') {
      if (size != 0) {
        Run(athom_test::Parse({line.data(), size}));
      }
      size = 0;
    } else if (size < line.size()) {
      line[size++] = c;
    }
  }
}
