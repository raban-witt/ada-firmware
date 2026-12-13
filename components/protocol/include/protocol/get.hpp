#pragma once

#include <cassert>
#include <cstdint>
#include <optional>
#include <utility>

namespace protocol {
enum class GetType : std::uint8_t {
  PING = 0,
  STATE = 1,
  CONFIG = 2,
  INFO = 3,
  COUNT,
};

using GetHeader = std::uint8_t;

[[nodiscard]] constexpr GetHeader EncodeGetHeader(GetType get_type) noexcept {
  assert(get_type < GetType::COUNT);
  return std::to_underlying(get_type);
}

[[nodiscard]] constexpr std::optional<GetType>
DecodeGetHeader(GetHeader header) noexcept {
  if (header >= std::to_underlying(GetType::COUNT)) {
    return std::nullopt;
  }
  return static_cast<GetType>(header);
}

static_assert(EncodeGetHeader(GetType::PING) == 0x00);
static_assert(DecodeGetHeader(0x00) == GetType::PING);
static_assert(!DecodeGetHeader(0xFF).has_value());
static_assert(!DecodeGetHeader(std::to_underlying(GetType::COUNT)).has_value());

} // namespace protocol
