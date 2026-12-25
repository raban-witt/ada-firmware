#pragma once

#include <esp_err.h>

#include "protocol/light_command.hpp"

namespace output {

[[nodiscard]] esp_err_t Init() noexcept;

[[nodiscard]] esp_err_t Start();

[[nodiscard]] bool Submit(const protocol::LightCommand& command) noexcept;

}  // namespace output
