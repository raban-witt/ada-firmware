#pragma once

#include <expected>
#include <string_view>

#include <esp_err.h>

namespace maintenance {
[[nodiscard]] esp_err_t Start(std::string_view password);

[[nodiscard]] std::expected<bool, esp_err_t> RegisterPowerCycle();

[[nodiscard]] esp_err_t ResetPowerCycleCount();
}  // namespace maintenance
