#include "maintenance.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <span>
#include <string_view>

#include <esp_app_desc.h>
#include <esp_check.h>
#include <esp_event.h>
#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include "ota.hpp"

namespace maintenance {
namespace {
constexpr char kTag[]{"Maintenance"};
constexpr std::uint8_t kChannel{1};
constexpr std::uint8_t kMaxConnections{1};

esp_err_t StartAccessPoint(std::string_view password) {
  if (password.size() < 8 || password.size() > 63 ||
      password.find('\0') != std::string_view::npos) {
    return ESP_ERR_INVALID_ARG;
  }

  std::array<std::uint8_t, 6> mac{};

  ESP_RETURN_ON_ERROR(esp_read_mac(mac.data(), ESP_MAC_WIFI_SOFTAP), kTag,
                      "Failed to read MAC");

  wifi_config_t ap_config{};
  auto &ap{ap_config.ap};

  const auto length{std::snprintf(
      reinterpret_cast<char *>(ap.ssid), std::size(ap.ssid),
      "ADA-Maintenance-%02X%02X%02X", static_cast<unsigned>(mac[3]),
      static_cast<unsigned>(mac[4]), static_cast<unsigned>(mac[5]))};

  if (length < 0 || length >= std::ssize(ap.ssid)) {
    return ESP_ERR_INVALID_SIZE;
  }

  ap.ssid_len = static_cast<std::uint8_t>(length);
  ap.channel = kChannel;
  ap.authmode = WIFI_AUTH_WPA2_PSK;
  ap.max_connection = kMaxConnections;

  std::ranges::copy(password, ap.password);

  ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "Network initialization failed");

  ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), kTag,
                      "Event loop creation failed");

  ESP_RETURN_ON_FALSE(esp_netif_create_default_wifi_ap() != nullptr, ESP_FAIL,
                      kTag, "Failed to create AP interface");

  wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
  wifi_config.nvs_enable = 0;

  ESP_RETURN_ON_ERROR(esp_wifi_init(&wifi_config), kTag,
                      "Wi-Fi initialization failed");

  ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), kTag,
                      "Failed to configure Wi-Fi storage");

  ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_AP), kTag,
                      "Failed to set AP mode");

  ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_AP, &ap_config), kTag,
                      "AP configuration failed");

  ESP_RETURN_ON_ERROR(esp_wifi_start(), kTag, "Wi-Fi startup failed");

  ESP_LOGI(kTag, "Access point started: %s",
           reinterpret_cast<const char *>(ap.ssid));

  return ESP_OK;
}

esp_err_t HandleInfo(httpd_req_t *request) {
  const auto *app{esp_app_get_description()};
  const auto *running{esp_ota_get_running_partition()};
  const auto *next{esp_ota_get_next_update_partition(nullptr)};

  std::array<std::uint8_t, 6> mac{};

  if (esp_read_mac(mac.data(), ESP_MAC_WIFI_STA) != ESP_OK) {
    return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                               "Failed to read MAC");
  }

  std::array<char, 384> response{};

  const auto length{std::snprintf(
      response.data(), response.size(),
      "Project: %.32s\n"
      "Version: %.32s\n"
      "ESP-IDF: %.32s\n"
      "Target: %s\n"
      "MAC: " MACSTR "\n"
      "Running partition: %.16s\n"
      "Update partition: %.16s\n"
      "Rollback possible: %s\n",
      app->project_name, app->version, app->idf_ver, CONFIG_IDF_TARGET,
      MAC2STR(mac.data()), running ? running->label : "none",
      next ? next->label : "none",
      esp_ota_check_rollback_is_possible() ? "yes" : "no")};

  if (length < 0 || length >= std::ssize(response)) {
    return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                               "Failed to generate response");
  }

  ESP_RETURN_ON_ERROR(httpd_resp_set_type(request, "text/plain"), kTag,
                      "Failed to set response type");

  return httpd_resp_send(request, response.data(), length);
}

esp_err_t HandleUpdate(httpd_req_t *request) {
  ota::Update update;

  if (const auto result{update.Begin(request->content_len)}; result != ESP_OK) {
    ESP_LOGE(kTag, "OTA begin failed: %s", esp_err_to_name(result));

    httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST,
                        esp_err_to_name(result));

    return ESP_FAIL;
  }

  static std::array<std::uint8_t, 4096> buffer;

  auto remaining{request->content_len};

  while (remaining > 0) {
    const auto received{httpd_req_recv(request,
                                       reinterpret_cast<char *>(buffer.data()),
                                       std::min(remaining, buffer.size()))};

    if (received <= 0) {
      ESP_LOGE(kTag, "Firmware reception failed");
      return ESP_FAIL;
    }

    const auto chunk{
        std::span{buffer}.first(static_cast<std::size_t>(received))};

    if (const auto result{update.Write(chunk)}; result != ESP_OK) {
      ESP_LOGE(kTag, "OTA write failed: %s", esp_err_to_name(result));

      httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                          esp_err_to_name(result));

      return ESP_FAIL;
    }

    remaining -= chunk.size();
  }

  if (const auto result{update.Finish()}; result != ESP_OK) {
    ESP_LOGE(kTag, "OTA finish failed: %s", esp_err_to_name(result));

    httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                        esp_err_to_name(result));

    return ESP_FAIL;
  }

  ESP_LOGI(kTag, "Firmware update successful");

  httpd_resp_sendstr(request, "Firmware updated. Rebooting.\n");

  vTaskDelay(pdMS_TO_TICKS(200));

  esp_restart();
}

esp_err_t HandleRollback(httpd_req_t *request) {
  const auto result{esp_ota_mark_app_invalid_rollback()};

  if (result != ESP_OK) {
    ESP_LOGE(kTag, "Rollback failed: %s", esp_err_to_name(result));

    if (result == ESP_ERR_OTA_ROLLBACK_FAILED) {
      ESP_RETURN_ON_ERROR(httpd_resp_set_status(request, "409 Conflict"), kTag,
                          "Failed to set response status");

      return httpd_resp_sendstr(request,
                                "No bootable rollback partition available.\n");
    }

    return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                               esp_err_to_name(result));
  }

  ESP_LOGI(kTag, "Rollback requested successfully");

  if (httpd_resp_sendstr(request, "Rollback successful. Rebooting.\n") !=
      ESP_OK) {
    ESP_LOGW(kTag, "Failed to send rollback response");
  }

  vTaskDelay(pdMS_TO_TICKS(200));

  esp_restart();
}

esp_err_t HandleReboot(httpd_req_t *request) {
  const auto result{httpd_resp_sendstr(request, "Rebooting.\n")};

  if (result != ESP_OK) {
    ESP_LOGW(kTag, "Failed to send reboot response: %s",
             esp_err_to_name(result));
  }

  vTaskDelay(pdMS_TO_TICKS(200));
  esp_restart();
}

esp_err_t StartHttpServer() {
  const httpd_config_t config = HTTPD_DEFAULT_CONFIG();

  httpd_handle_t server{};

  ESP_RETURN_ON_ERROR(httpd_start(&server, &config), kTag,
                      "HTTP server startup failed");

  constexpr httpd_uri_t info{
      .uri = "/info",
      .method = HTTP_GET,
      .handler = HandleInfo,
      .user_ctx = nullptr,
  };

  if (const auto result{httpd_register_uri_handler(server, &info)};
      result != ESP_OK) {
    httpd_stop(server);
    return result;
  }

  constexpr httpd_uri_t update{
      .uri = "/update",
      .method = HTTP_POST,
      .handler = HandleUpdate,
      .user_ctx = nullptr,
  };

  if (const auto result{httpd_register_uri_handler(server, &update)};
      result != ESP_OK) {
    httpd_stop(server);
    return result;
  }

  constexpr httpd_uri_t rollback{
      .uri = "/rollback",
      .method = HTTP_POST,
      .handler = HandleRollback,
      .user_ctx = nullptr,
  };

  if (const auto result{httpd_register_uri_handler(server, &rollback)};
      result != ESP_OK) {
    httpd_stop(server);
    return result;
  }

  const httpd_uri_t reboot_uri{
      .uri = "/reboot",
      .method = HTTP_POST,
      .handler = HandleReboot,
      .user_ctx = nullptr,
  };

  ESP_RETURN_ON_ERROR(httpd_register_uri_handler(server, &reboot_uri), kTag,
                      "Failed to register reboot handler");

  ESP_LOGI(kTag, "HTTP server started");

  return ESP_OK;
}

} // namespace

esp_err_t Start(std::string_view password) {
  ESP_RETURN_ON_ERROR(StartAccessPoint(password), kTag,
                      "Access point startup failed");

  return StartHttpServer();
}

} // namespace maintenance
