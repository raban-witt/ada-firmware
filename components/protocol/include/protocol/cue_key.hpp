#pragma once

#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "protocol/serialization.hpp"

namespace protocol {

using SessionId = std::uint32_t;
using CueId = std::uint32_t;

struct CueKey {
  // Session comes first so a new controller boot supersedes every older cue.
  SessionId session_id{};
  CueId cue_id{};

  static constexpr std::size_t kLength{sizeof(SessionId) + sizeof(CueId)};

  constexpr auto operator<=>(const CueKey&) const = default;
};

[[nodiscard]] constexpr bool IsValid(CueKey key) noexcept {
  return key.session_id != 0 && key.cue_id != 0;
}

constexpr void EncodeCueKey(
  std::span<std::uint8_t, CueKey::kLength> bytes,
  CueKey key
) noexcept {
  assert(IsValid(key));
  WriteUint32LE(bytes, 0, key.session_id);
  WriteUint32LE(bytes, sizeof(SessionId), key.cue_id);
}

[[nodiscard]] constexpr std::optional<CueKey> DecodeCueKey(
  std::span<const std::uint8_t, CueKey::kLength> bytes
) noexcept {
  const CueKey key{
    ReadUint32LE(bytes, 0),
    ReadUint32LE(bytes, sizeof(SessionId)),
  };
  if (!IsValid(key)) {
    return std::nullopt;
  }
  return key;
}

}  // namespace protocol
