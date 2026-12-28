#pragma once

#include <esp_err.h>

#include "prepare_stats.hpp"

namespace application {

[[nodiscard]] esp_err_t Start();

enum class StatsAction { Read, BeginRssiWindow };

[[nodiscard]] receiver::PrepareStats GetPrepareStats(
  StatsAction action = StatsAction::Read
) noexcept;

}  // namespace application
