#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "protocol/light_command.hpp"

namespace controller::radio {

enum class Target { Single, All };

inline constexpr std::size_t kReplyDepth{8};

struct Discovery {
  std::array<std::uint32_t, kReplyDepth> suffixes{};
  std::size_t count{};
};

// Single caller. Each PING replaces the previous selection.
void Init();
[[nodiscard]] std::optional<Discovery> Discover(Target target);
[[nodiscard]] bool HasTarget(Target target) noexcept;
[[nodiscard]] bool Send(Target target, const protocol::LightCommand& command);

}  // namespace controller::radio
