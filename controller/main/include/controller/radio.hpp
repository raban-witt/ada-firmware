#pragma once

#include "protocol/light_command.hpp"

namespace controller::radio {

// Single caller. Discover clears the previous selection before each PING.
void Init();
void Discover();
[[nodiscard]] bool HasTarget() noexcept;
[[nodiscard]] bool Send(const protocol::LightCommand& command);

}  // namespace controller::radio
