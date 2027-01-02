#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "light/update.hpp"
#include "protocol/cue_key.hpp"
#include "protocol/update.hpp"

namespace protocol {

struct Prepare {
  CueKey key{};
  light::Update update{};

  constexpr bool operator==(const Prepare&) const = default;

  [[nodiscard]] constexpr std::optional<std::size_t> Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    if (!key.IsValid() || bytes.size() < CueKey::kLength) {
      return std::nullopt;
    }

    const auto size{
      UpdateCodec::Encode(bytes.subspan(CueKey::kLength), update)
    };

    if (!size || !key.Encode(bytes.first<CueKey::kLength>())) {
      return std::nullopt;
    }

    return CueKey::kLength + *size;
  }

  [[nodiscard]] static constexpr bool
  DecodeInto(std::span<const std::uint8_t> bytes, Prepare& result) noexcept {
    if (bytes.size() < CueKey::kLength) {
      return false;
    }

    const auto key{CueKey::Decode(bytes.first<CueKey::kLength>())};

    if (!key) {
      return false;
    }

    result.key = *key;
    return UpdateCodec::DecodeInto(
      bytes.subspan<CueKey::kLength>(),
      result.update
    );
  }
};

}  // namespace protocol
