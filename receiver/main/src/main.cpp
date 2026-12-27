#include <optional>

#include <esp_err.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>

#include "application.hpp"
#include "maintenance.hpp"
#include "ota.hpp"
#include "output.hpp"

namespace {

constexpr char kTag[]{"Receiver"};
constexpr auto kPowerCycleWindow{pdMS_TO_TICKS(3000)};
constexpr char kMaintenancePassword[]{"REPLACE_WITH_PASSWORD"};

enum class MaintenanceReason {
  PowerCycle,
  StorageFailure,
  HardwareFailure,
};

[[nodiscard]] esp_err_t StartNormalOperation() {
  ESP_LOGI(kTag, "Starting normal operation");

  if (const auto result{application::Start()}; result != ESP_OK) {
    return result;
  }

  return ota::ConfirmFirmware();
}

[[nodiscard]] std::optional<MaintenanceReason> InitializeReceiver() {
  if (const auto result{output::Init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Output initialization failed: %s", esp_err_to_name(result));
    return MaintenanceReason::HardwareFailure;
  }

  if (const auto result{nvs_flash_init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "NVS initialization failed: %s", esp_err_to_name(result));

    return MaintenanceReason::StorageFailure;
  }

  const auto power_cycle{maintenance::RegisterPowerCycle()};

  if (!power_cycle) {
    ESP_LOGE(
      kTag,
      "Power cycle registration failed: %s",
      esp_err_to_name(power_cycle.error())
    );

    return MaintenanceReason::StorageFailure;
  }

  if (*power_cycle) {
    return MaintenanceReason::PowerCycle;
  }

  if (const auto result{output::Start()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Output startup failed: %s", esp_err_to_name(result));

    return MaintenanceReason::HardwareFailure;
  }

  return std::nullopt;
}

void StartMaintenance(MaintenanceReason reason) {
  ESP_LOGI(kTag, "Starting maintenance mode");

  if (const auto result{maintenance::Start(kMaintenancePassword)};
      result != ESP_OK) {
    ESP_LOGE(kTag, "Maintenance startup failed: %s", esp_err_to_name(result));
    return;
  }

  if (reason != MaintenanceReason::PowerCycle) {
    ESP_LOGW(kTag, "Skipping firmware confirmation");
    return;
  }

  if (const auto result{ota::ConfirmFirmware()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Firmware confirmation failed: %s", esp_err_to_name(result));
  }
}

}  // namespace

extern "C" void app_main() {
  auto start_tick{xTaskGetTickCount()};

  ESP_LOGI(kTag, "Application starting");

  if (const auto maintenance_reason{InitializeReceiver()}) {
    StartMaintenance(*maintenance_reason);
    return;
  }

  if (const auto result{StartNormalOperation()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Normal startup failed: %s", esp_err_to_name(result));
    return;
  }

  xTaskDelayUntil(&start_tick, kPowerCycleWindow);

  if (const auto result{maintenance::ResetPowerCycleCount()};
      result != ESP_OK) {
    ESP_LOGE(
      kTag,
      "Failed to reset power cycle count: %s",
      esp_err_to_name(result)
    );
  }
}
