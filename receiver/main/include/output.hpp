#pragma once

#include <esp_err.h>

#include "protocol/set.hpp"

namespace output {

[[nodiscard]] esp_err_t Init() noexcept;

[[nodiscard]] esp_err_t Set(const protocol::LightSet& command) noexcept;

}  // namespace output
