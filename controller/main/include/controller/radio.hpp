#pragma once

#include <cstdint>
#include <optional>

#include "protocol/light_command.hpp"

namespace controller::radio {

// Single caller. Discover clears the previous selection before each PING.
void Init();
// Returns the last three MAC bytes of the selected peer.
[[nodiscard]] std::optional<std::uint32_t> Discover();
[[nodiscard]] bool HasTarget() noexcept;
[[nodiscard]] bool Send(const protocol::LightCommand& command);

}  // namespace controller::radio
