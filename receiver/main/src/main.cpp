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

void StartNormalOperation() {
  ESP_LOGI(kTag, "Starting normal operation");

  output::Start();
  application::Start();

  ESP_ERROR_CHECK(ota::ConfirmFirmware());
}

[[nodiscard]] std::optional<MaintenanceReason> InitializeReceiver() {
  const auto output_result{output::Init()};

  if (output_result != ESP_OK) {
    ESP_LOGE(
      kTag,
      "Output initialization failed: %s",
      esp_err_to_name(output_result)
    );
  }

  if (const auto result{nvs_flash_init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "NVS initialization failed: %s", esp_err_to_name(result));

    return MaintenanceReason::StorageFailure;
  }

  if (output_result != ESP_OK) {
    return MaintenanceReason::HardwareFailure;
  }

  const auto result{maintenance::RegisterPowerCycle()};

  if (!result) {
    ESP_LOGE(
      kTag,
      "Power cycle registration failed: %s",
      esp_err_to_name(result.error())
    );

    return MaintenanceReason::StorageFailure;
  }

  if (*result) {
    return MaintenanceReason::PowerCycle;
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

  StartNormalOperation();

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
