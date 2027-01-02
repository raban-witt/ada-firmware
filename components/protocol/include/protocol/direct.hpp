#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "light/update.hpp"
#include "protocol/header.hpp"
#include "protocol/update.hpp"

namespace protocol {

struct Direct {
  static constexpr auto kCommandId{CommandId::Direct};
  const light::Update& update;

  [[nodiscard]] constexpr std::optional<std::size_t> Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    return UpdateCodec::Encode(bytes, update);
  }

  [[nodiscard]] static constexpr bool DecodeInto(
    std::span<const std::uint8_t> bytes,
    light::Update& update
  ) noexcept {
    return UpdateCodec::DecodeInto(bytes, update);
  }
};

}  // namespace protocol
