#pragma once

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
  static constexpr std::size_t kLength{sizeof(SessionId) + sizeof(CueId)};

  // Compare sessions first so a new controller boot supersedes older cues.
  SessionId session_id{};
  CueId cue_id{};

  constexpr auto operator<=>(const CueKey&) const = default;

  [[nodiscard]] constexpr bool IsValid() const noexcept {
    return session_id != 0 && cue_id != 0;
  }

  [[nodiscard]] constexpr std::optional<std::size_t> Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    if (!IsValid() || bytes.size() < kLength) {
      return std::nullopt;
    }

    WriteUint32LE(bytes, 0, session_id);
    WriteUint32LE(bytes, sizeof(SessionId), cue_id);

    return kLength;
  }

  [[nodiscard]] static constexpr std::optional<CueKey> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    if (bytes.size() != kLength) {
      return std::nullopt;
    }

    const CueKey key{
      .session_id = ReadUint32LE(bytes, 0),
      .cue_id = ReadUint32LE(bytes, sizeof(SessionId)),
    };

    if (!key.IsValid()) {
      return std::nullopt;
    }

    return key;
  }
};

}  // namespace protocol
