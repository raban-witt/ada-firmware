#pragma once

#include <esp_err.h>

#include "prepare_stats.hpp"

namespace application {

[[nodiscard]] esp_err_t Start();

[[nodiscard]] receiver::PrepareStats GetPrepareStats() noexcept;

}  // namespace application
