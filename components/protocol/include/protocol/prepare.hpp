#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "light/update.hpp"
#include "protocol/cue_key.hpp"
#include "protocol/header.hpp"
#include "protocol/light_update.hpp"

namespace protocol {

struct Prepare {
  CueKey key{};
  light::Update update{};

  static constexpr auto kCommandId{CommandId::Prepare};
  static constexpr std::size_t kMaxPayloadLength{
    CueKey::kLength + kMaxLightUpdateLength
  };

  constexpr bool operator==(const Prepare&) const = default;

  [[nodiscard]] constexpr std::size_t Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    if (!IsValid(key) || bytes.size() < CueKey::kLength) {
      return 0;
    }
    const auto size{EncodeLightUpdate(bytes.subspan(CueKey::kLength), update)};
    if (size == 0) {
      return 0;
    }
    EncodeCueKey(bytes.first<CueKey::kLength>(), key);
    return CueKey::kLength + size;
  }

  [[nodiscard]] static constexpr std::optional<Prepare> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    if (bytes.size() < CueKey::kLength) {
      return std::nullopt;
    }

    const auto key{DecodeCueKey(bytes.first<CueKey::kLength>())};

    if (!key) {
      return std::nullopt;
    }

    const auto command{LightUpdate::Decode(bytes.subspan(CueKey::kLength))};

    if (!command) {
      return std::nullopt;
    }

    return Prepare{*key, command->update};
  }
};

}  // namespace protocol
