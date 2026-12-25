#include <array>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include <esp_app_desc.h>
#include <esp_err.h>
#include <esp_flash.h>
#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "maintenance/http.hpp"
#include "ota.hpp"
#include "password.local.hpp"

namespace {

constexpr char kTag[]{"Migration"};
static_assert(sizeof(kPassword) == 33);

const esp_partition_t* OtherSlot() {
  const auto* running{esp_ota_get_running_partition()};
  const auto* next{esp_ota_get_next_update_partition(nullptr)};
  if (!running || !next || esp_ota_get_app_partition_count() != 2) {
    return nullptr;
  }

  const auto a{running->subtype};
  const auto b{next->subtype};
  constexpr auto kSlot0{ESP_PARTITION_SUBTYPE_APP_OTA_0};
  constexpr auto kSlot1{ESP_PARTITION_SUBTYPE_APP_OTA_1};
  if ((a == kSlot0 && b == kSlot1) || (a == kSlot1 && b == kSlot0)) {
    return next;
  }
  return nullptr;
}

bool Requested(httpd_req_t* request, std::string_view action) {
  char value[32]{};
  return httpd_req_get_hdr_value_str(
           request, "X-ADA-Action", value, sizeof(value)
         ) == ESP_OK &&
         action == value;
}

esp_err_t Reject(httpd_req_t* request, const char* message) {
  httpd_resp_set_status(request, "409 Conflict");
  httpd_resp_set_hdr(request, "Connection", "close");
  httpd_resp_sendstr(request, message);
  return ESP_FAIL;
}

esp_err_t HandleInfo(httpd_req_t* request) {
  std::uint32_t size{};
  const auto result{esp_flash_get_physical_size(nullptr, &size)};
  const auto* running{esp_ota_get_running_partition()};
  const auto* other{OtherSlot()};
  httpd_resp_set_type(request, "text/plain");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");

  char line[256]{};
  std::snprintf(
    line, sizeof(line),
    "Target: ESP32-C3\nFlash bytes: %lu (%s)\n"
    "Other OTA slot: %.16s\n"
    "Type Subtype Offset Size(bytes) Label\n",
    static_cast<unsigned long>(size), esp_err_to_name(result),
    other ? other->label : "unavailable"
  );
  if (httpd_resp_sendstr_chunk(request, line) != ESP_OK) {
    return ESP_FAIL;
  }

  auto it{esp_partition_find(
    ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr
  )};
  while (it) {
    const auto* part{esp_partition_get(it)};
    std::snprintf(
      line, sizeof(line), "%02x %02x 0x%08lx %lu %.16s%s\n",
      static_cast<unsigned>(part->type), static_cast<unsigned>(part->subtype),
      static_cast<unsigned long>(part->address),
      static_cast<unsigned long>(part->size), part->label,
      running && part->address == running->address ? " [running]" : ""
    );
    auto sent{httpd_resp_sendstr_chunk(request, line)};
    if (sent == ESP_OK && part->type == ESP_PARTITION_TYPE_APP) {
      esp_app_desc_t app{};
      const auto status{esp_ota_get_partition_description(part, &app)};
      if (status == ESP_OK) {
        std::snprintf(
          line, sizeof(line), "  Project: %.32s Version: %.32s IDF: %.32s\n",
          app.project_name, app.version, app.idf_ver
        );
      } else {
        std::snprintf(
          line, sizeof(line), "  App metadata: %s\n", esp_err_to_name(status)
        );
      }
      sent = httpd_resp_sendstr_chunk(request, line);
    }
    if (sent != ESP_OK) {
      esp_partition_iterator_release(it);
      return ESP_FAIL;
    }
    it = esp_partition_next(it);
  }
  return httpd_resp_send_chunk(request, nullptr, 0);
}

esp_err_t HandleBackup(httpd_req_t* request) {
  const auto* other{OtherSlot()};
  if (!other || other->encrypted || !Requested(request, "backup")) {
    return Reject(request, "Backup unavailable or missing confirmation.");
  }

  httpd_resp_set_type(request, "application/octet-stream");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  static std::array<char, 4096> buffer;
  for (std::size_t offset{}; offset < other->size;) {
    const auto remaining{other->size - offset};
    const auto count{remaining < buffer.size() ? remaining : buffer.size()};
    if (esp_partition_read(other, offset, buffer.data(), count) != ESP_OK ||
        httpd_resp_send_chunk(request, buffer.data(), count) != ESP_OK) {
      return ESP_FAIL;
    }
    offset += count;
  }
  return httpd_resp_send_chunk(request, nullptr, 0);
}

esp_err_t HandleReturn(httpd_req_t* request) {
  const auto* other{OtherSlot()};
  if (!other || !Requested(request, "boot-other-slot")) {
    return Reject(request, "Check the other slot and confirm explicitly.");
  }

  // The IDF validates the selected image before changing the boot partition.
  const auto result{esp_ota_set_boot_partition(other)};
  if (result != ESP_OK) {
    return Reject(request, esp_err_to_name(result));
  }
  httpd_resp_sendstr(request, "Booting the other slot.\n");
  vTaskDelay(pdMS_TO_TICKS(300));
  esp_restart();
}

esp_err_t HandleUpdate(httpd_req_t* request) {
  const auto* other{OtherSlot()};
  if (!other || !Requested(request, "overwrite-other-slot") ||
      request->content_len == 0 || request->content_len > other->size) {
    return Reject(request, "Check image size and confirm slot overwrite.");
  }
  const auto result{ota::ConfirmFirmware()};
  if (result != ESP_OK) {
    return Reject(request, esp_err_to_name(result));
  }
  return maintenance::HandleUpdate(request);
}

esp_err_t StartServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.stack_size = 8192;
  httpd_handle_t server{};
  const auto result{httpd_start(&server, &config)};
  if (result != ESP_OK) {
    return result;
  }

  constexpr std::array routes{
    httpd_uri_t{
      .uri = "/info",
      .method = HTTP_GET,
      .handler = HandleInfo,
      .user_ctx = nullptr,
    },
    httpd_uri_t{
      .uri = "/backup",
      .method = HTTP_GET,
      .handler = HandleBackup,
      .user_ctx = nullptr,
    },
    httpd_uri_t{
      .uri = "/return",
      .method = HTTP_POST,
      .handler = HandleReturn,
      .user_ctx = nullptr,
    },
    httpd_uri_t{
      .uri = "/update",
      .method = HTTP_POST,
      .handler = HandleUpdate,
      .user_ctx = nullptr,
    },
  };
  for (const auto& route : routes) {
    const auto status{httpd_register_uri_handler(server, &route)};
    if (status != ESP_OK) {
      httpd_stop(server);
      return status;
    }
  }
  return ESP_OK;
}

}  // namespace

extern "C" void app_main() {
  auto result{maintenance::StartAccessPoint(kPassword)};
  if (result == ESP_OK) {
    result = StartServer();
  }
  if (result != ESP_OK) {
    ESP_LOGE(kTag, "Startup failed: %s", esp_err_to_name(result));
  }
}
