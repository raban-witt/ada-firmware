#include "groups/storage.hpp"

#include <cstddef>
#include <expected>
#include <utility>

#include <esp_err.h>
#include <nvs.h>
#include <nvs_handle.hpp>

#include "groups/membership.hpp"

namespace groups::storage {
namespace {

constexpr char kNvsNamespace[]{"receiver"};
constexpr char kGroupsKey[]{"groups"};

}  // namespace

std::expected<Membership, esp_err_t> Load() {
  esp_err_t result{ESP_OK};
  auto handle{nvs::open_nvs_handle(kNvsNamespace, NVS_READONLY, &result)};

  if (result == ESP_ERR_NVS_NOT_FOUND) {
    return Membership{};
  }

  if (result != ESP_OK) {
    return std::unexpected{result};
  }

  std::size_t size{};
  result = handle->get_item_size(nvs::ItemType::BLOB, kGroupsKey, size);

  if (result == ESP_ERR_NVS_NOT_FOUND) {
    return Membership{};
  }

  if (result != ESP_OK) {
    return std::unexpected{result};
  }

  Membership::Bitmap bitmap{};

  if (size != bitmap.size()) {
    return std::unexpected{ESP_ERR_NVS_INVALID_LENGTH};
  }

  result = handle->get_blob(kGroupsKey, bitmap.data(), bitmap.size());

  if (result != ESP_OK) {
    return std::unexpected{result};
  }

  return std::expected<Membership, esp_err_t>{std::in_place, bitmap};
}

esp_err_t Save(const Membership& membership) {
  esp_err_t result{ESP_OK};
  auto handle{nvs::open_nvs_handle(kNvsNamespace, NVS_READWRITE, &result)};

  if (result != ESP_OK) {
    return result;
  }

  const auto& bitmap{membership.bitmap()};
  result = handle->set_blob(kGroupsKey, bitmap.data(), bitmap.size());

  if (result != ESP_OK) {
    return result;
  }

  return handle->commit();
}

}  // namespace groups::storage
