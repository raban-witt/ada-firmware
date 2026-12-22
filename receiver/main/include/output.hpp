#pragma once

#include <variant>

#include <esp_err.h>

#include "protocol/fade.hpp"
#include "protocol/set.hpp"

namespace output {

using Command = std::
  variant<protocol::LightSet, protocol::LightFadeTo, protocol::LightFadeFromTo>;

[[nodiscard]] esp_err_t Init() noexcept;

[[nodiscard]] esp_err_t Start();

[[nodiscard]] bool Submit(const Command& command) noexcept;

}  // namespace output
