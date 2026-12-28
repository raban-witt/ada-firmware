#include <array>
#include <cstring>
#include <string_view>

#include <esp_app_desc.h>
#include <esp_http_server.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>

#include "application.hpp"
#include "athom/session.hpp"
#include "espnow.hpp"
#include "maintenance/http.hpp"
#include "output.hpp"
#include "password.local.hpp"
#include "stats_json.hpp"
#include "stats_store.hpp"

namespace {

using athom::Phase;
static_assert(sizeof(kPassword) == 33);

// app_main initializes the session before publishing routes. Only the
// synchronous HTTP server task changes it afterwards.
Phase phase{Phase::Locked};
bool selected{};

[[nodiscard]] bool MigrationSelected() {
  const auto* boot{esp_ota_get_boot_partition()};
  return selected && boot && boot->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1 &&
         athom::Slot{boot->address, boot->size} == athom::kMigrationSlot;
}

[[nodiscard]] bool PrepareReturn() {
  selected = false;
  const auto* running{esp_ota_get_running_partition()};
  const auto* other{esp_ota_get_next_update_partition(nullptr)};
  esp_app_desc_t app{};
  if (!running || !other ||
      running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 ||
      other->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1 ||
      esp_ota_get_partition_description(other, &app) != ESP_OK) {
    return false;
  }

  const std::string_view project{
    app.project_name, strnlen(app.project_name, sizeof(app.project_name))
  };
  if (!athom::ValidLayout(
        esp_ota_get_app_partition_count(),
        {running->address, running->size},
        {other->address, other->size},
        project
      )) {
    return false;
  }

  // This validates the image and changes otadata, never the app1 image.
  selected = esp_ota_set_boot_partition(other) == ESP_OK;
  return MigrationSelected();
}

esp_err_t Info(httpd_req_t* request) {
  httpd_resp_set_type(request, "text/plain");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  if (!MigrationSelected()) {
    return httpd_resp_sendstr(request, "ada_athom_rx LOCKED, next: unknown\n");
  }
  switch (phase) {
    case Phase::Ready:
      return httpd_resp_sendstr(
        request, "ada_athom_rx READY, next: ada_migration, radio: off\n"
      );
    case Phase::Running:
      return httpd_resp_sendstr(
        request, "ada_athom_rx RUNNING, next: ada_migration, radio: on\n"
      );
    default:
      return httpd_resp_sendstr(
        request, "ada_athom_rx LOCKED, next: ada_migration\n"
      );
  }
}

esp_err_t Reject(httpd_req_t* request) {
  httpd_resp_set_status(request, "409 Conflict");
  httpd_resp_set_hdr(request, "Connection", "close");
  httpd_resp_sendstr(request, "Action rejected. Check /info.\n");
  return ESP_FAIL;
}

using Action = std::array<char, 32>;

[[nodiscard]] Action ReadAction(httpd_req_t* request) {
  Action action{};
  if (httpd_req_get_hdr_value_str(
        request, "X-ADA-Action", action.data(), action.size()
      ) != ESP_OK) {
    return {};
  }
  return action;
}

esp_err_t Stats(httpd_req_t* request) {
  auto action{receiver::StatsAction::Read};
  if (request->method == HTTP_POST) {
    const auto header{ReadAction(request)};
    if (request->content_len != 0 || std::string_view{header.data()} != "begin-rssi") {
      return Reject(request);
    }
    action = receiver::StatsAction::BeginRssiWindow;
  }
  receiver::StatsJson buffer{};
  const auto snapshot{receiver::StatsStore::Snapshot(action)};
  const auto json{receiver::FormatStats(buffer, snapshot)};
  if (json.empty()) {
    return httpd_resp_send_500(request);
  }
  httpd_resp_set_type(request, "application/json");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  return httpd_resp_send(request, json.data(), json.size());
}

esp_err_t StartReceiver(httpd_req_t* request) {
  const auto action{ReadAction(request)};
  if (!athom::CanStart(
        phase, MigrationSelected(), action.data(), request->content_len
      )) {
    return Reject(request);
  }

  // A partial startup must not be retried in the same session.
  phase = Phase::Failed;
  if (output::Start() != ESP_OK || application::Start() != ESP_OK) {
    return Reject(request);
  }
  phase = Phase::Running;
  return Info(request);
}

esp_err_t Return(httpd_req_t* request) {
  const auto action{ReadAction(request)};
  if (!athom::CanReturn(action.data(), request->content_len) ||
      (!MigrationSelected() && !PrepareReturn())) {
    return Reject(request);
  }
  httpd_resp_sendstr(request, "Restarting into ada_migration.\n");
  vTaskDelay(pdMS_TO_TICKS(300));
  esp_restart();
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
      .uri = "/stats",
      .method = HTTP_POST,
      .handler = Stats,
      .user_ctx = nullptr,
    },
    httpd_uri_t{
      .uri = "/stats",
      .method = HTTP_GET,
      .handler = Stats,
      .user_ctx = nullptr,
    },
    httpd_uri_t{
      .uri = "/return",
      .method = HTTP_POST,
      .handler = Return,
      .user_ctx = nullptr,
    },
    httpd_uri_t{
      .uri = "/start",
      .method = HTTP_POST,
      .handler = StartReceiver,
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
  const bool can_return{PrepareReturn()};
  if (can_return && output::Init() == ESP_OK && nvs_flash_init() == ESP_OK) {
    phase = Phase::Ready;
  }

  if (maintenance::StartAccessPoint(kPassword, espnow::kChannel) != ESP_OK ||
      !StartServer()) {
    if (can_return) {
      esp_restart();
    }
  }
}
