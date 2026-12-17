#include "maintenance.hpp"

#include <cstdint>
#include <expected>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_handle.hpp"

namespace maintenance {
namespace {

constexpr auto kTag{"PowerCycle"};
constexpr auto kNamespace{"maintenance"};
constexpr auto kKey{"power_cycles"};

constexpr std::uint8_t kRequiredPowerCycles{5};

std::expected<std::uint8_t, esp_err_t> ReadCount(nvs::NVSHandle &handle) {
  std::uint8_t count{};

  const auto result{handle.get_item(kKey, count)};

  if (result == ESP_OK) {
    return count;
  }

  if (result == ESP_ERR_NVS_NOT_FOUND) {
    return 0;
  }

  return std::unexpected{result};
}

esp_err_t WriteCount(nvs::NVSHandle &handle, std::uint8_t count) {
  ESP_RETURN_ON_ERROR(handle.set_item(kKey, count), kTag,
                      "Failed to write power cycle count");

  return handle.commit();
}

} // namespace

std::expected<bool, esp_err_t> RegisterPowerCycle() {
  if (esp_reset_reason() != ESP_RST_POWERON) {
    return false;
  }

  esp_err_t result{};

  const auto handle{nvs::open_nvs_handle(kNamespace, NVS_READWRITE, &result)};

  if (result != ESP_OK) {
    return std::unexpected{result};
  }

  const auto count{ReadCount(*handle)};

  if (!count) {
    return std::unexpected{count.error()};
  }

  const bool threshold_reached{*count >= kRequiredPowerCycles - 1};

  const auto next_count{threshold_reached
                            ? std::uint8_t{0}
                            : static_cast<std::uint8_t>(*count + 1)};

  if (const auto result{WriteCount(*handle, next_count)}; result != ESP_OK) {
    return std::unexpected{result};
  }

  if (threshold_reached) {
    ESP_LOGI(kTag, "Maintenance requested");
  } else {
    ESP_LOGI(kTag, "Power cycle %u/%u", static_cast<unsigned>(next_count),
             static_cast<unsigned>(kRequiredPowerCycles));
  }

  return threshold_reached;
}

esp_err_t ResetPowerCycleCount() {
  esp_err_t result{};

  const auto handle{nvs::open_nvs_handle(kNamespace, NVS_READWRITE, &result)};

  ESP_RETURN_ON_ERROR(result, kTag, "Failed to open NVS");

  const auto count{ReadCount(*handle)};

  if (!count) {
    return count.error();
  }

  if (*count == 0) {
    return ESP_OK;
  }

  ESP_RETURN_ON_ERROR(WriteCount(*handle, 0), kTag,
                      "Failed to reset power cycle count");

  ESP_LOGI(kTag, "Power cycle count reset");

  return ESP_OK;
}

} // namespace maintenance
