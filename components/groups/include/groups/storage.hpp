#pragma once

#include <expected>

#include <esp_err.h>

#include "groups/membership.hpp"

namespace groups::storage {

[[nodiscard]] std::expected<Membership, esp_err_t> Load();

[[nodiscard]] esp_err_t Save(const Membership& membership);

}  // namespace groups::storage
