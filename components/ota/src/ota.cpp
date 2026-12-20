#include "ota.hpp"

#include <esp_log.h>

namespace ota {
namespace {

constexpr char kTag[]{"OTA"};

}  // namespace

esp_err_t ConfirmFirmware() {
  const auto* partition{esp_ota_get_running_partition()};

  esp_ota_img_states_t state{};

  const auto result{esp_ota_get_state_partition(partition, &state)};

  if (result == ESP_ERR_NOT_FOUND) {
    return ESP_OK;
  }

  if (result != ESP_OK) {
    return result;
  }

  if (state != ESP_OTA_IMG_PENDING_VERIFY) {
    return ESP_OK;
  }

  const auto confirm_result{esp_ota_mark_app_valid_cancel_rollback()};

  if (confirm_result == ESP_OK) {
    ESP_LOGI(kTag, "Firmware confirmed");
  }

  return confirm_result;
}

Update::~Update() noexcept {
  if (partition_) {
    esp_ota_abort(handle_);
  }
}

esp_err_t Update::Begin(std::size_t image_size) noexcept {
  if (partition_) {
    return ESP_ERR_INVALID_STATE;
  }

  const auto* partition{esp_ota_get_next_update_partition(nullptr)};

  if (!partition) {
    return ESP_ERR_NOT_FOUND;
  }

  if (image_size == 0 || image_size > partition->size) {
    return ESP_ERR_INVALID_SIZE;
  }

  const auto result{esp_ota_begin(partition, image_size, &handle_)};

  if (result != ESP_OK) {
    return result;
  }

  partition_ = partition;
  image_size_ = image_size;
  bytes_written_ = 0;

  return ESP_OK;
}

esp_err_t Update::Write(std::span<const std::uint8_t> data) noexcept {
  if (!partition_) {
    return ESP_ERR_INVALID_STATE;
  }

  if (data.empty()) {
    return ESP_OK;
  }

  const auto remaining{image_size_ - bytes_written_};

  if (data.size() > remaining) {
    return ESP_ERR_INVALID_SIZE;
  }

  const auto result{esp_ota_write(handle_, data.data(), data.size())};

  if (result != ESP_OK) {
    return result;
  }

  bytes_written_ += data.size();

  return ESP_OK;
}

esp_err_t Update::Finish() noexcept {
  if (!partition_) {
    return ESP_ERR_INVALID_STATE;
  }

  if (bytes_written_ != image_size_) {
    return ESP_ERR_INVALID_SIZE;
  }

  const auto* partition{partition_};

  const auto result{esp_ota_end(handle_)};

  partition_ = nullptr;
  handle_ = {};

  if (result != ESP_OK) {
    return result;
  }

  return esp_ota_set_boot_partition(partition);
}

}  // namespace ota
