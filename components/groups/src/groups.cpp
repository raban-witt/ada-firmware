#include "groups.hpp"

#include <cstddef>
#include <cstdint>

#include <esp_err.h>
#include <nvs.h>
#include <nvs_handle.hpp>

namespace groups {
namespace {
constexpr char kNvsNamespace[]{"receiver"};
constexpr char kGroupsKey[]{"groups"};
}  // namespace

void Membership::Add(std::uint8_t group_id) noexcept {
  if (group_id == 0) {
    return;
  }

  const auto byte_index{group_id / 8};
  const auto bit_index{group_id % 8};
  const auto mask{1u << bit_index};

  data_[byte_index] |= static_cast<std::uint8_t>(mask);
}

void Membership::Remove(std::uint8_t group_id) noexcept {
  if (group_id == 0) {
    return;
  }

  const auto byte_index{group_id / 8};
  const auto bit_index{group_id % 8};
  const auto mask{1u << bit_index};

  data_[byte_index] &= static_cast<std::uint8_t>(~mask);
}

void Membership::Clear() noexcept {
  data_.fill(0);
}

bool Membership::Contains(std::uint8_t group_id) const noexcept {
  if (group_id == 0) {
    return false;
  }

  const auto byte_index{group_id / 8};
  const auto bit_index{group_id % 8};
  const auto mask{1u << bit_index};

  return (data_[byte_index] & mask) != 0;
}

esp_err_t Membership::Load() {
  esp_err_t result{ESP_OK};

  auto handle{nvs::open_nvs_handle(kNvsNamespace, NVS_READONLY, &result)};

  if (result == ESP_ERR_NVS_NOT_FOUND) {
    Clear();
    return ESP_OK;
  }

  if (result != ESP_OK) {
    return result;
  }

  std::size_t size{};

  result = handle->get_item_size(nvs::ItemType::BLOB, kGroupsKey, size);

  if (result == ESP_ERR_NVS_NOT_FOUND) {
    Clear();
    return ESP_OK;
  }

  if (result != ESP_OK) {
    return result;
  }

  if (size != data_.size()) {
    return ESP_ERR_NVS_INVALID_LENGTH;
  }

  result = handle->get_blob(kGroupsKey, data_.data(), data_.size());

  if (result != ESP_OK) {
    return result;
  }

  data_[0] &= 0b11111110;

  return ESP_OK;
}

esp_err_t Membership::Save() const {
  esp_err_t result{ESP_OK};

  auto handle{nvs::open_nvs_handle(kNvsNamespace, NVS_READWRITE, &result)};

  if (result != ESP_OK) {
    return result;
  }

  result = handle->set_blob(kGroupsKey, data_.data(), data_.size());

  if (result != ESP_OK) {
    return result;
  }

  return handle->commit();
}

}  // namespace groups
