#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "protocol/header.hpp"

namespace protocol {

template <typename T>
concept Command = requires(
  const T& command,
  std::span<std::uint8_t> output,
  std::span<const std::uint8_t> input
) {
  { T::kMaxPayloadLength } -> std::convertible_to<std::size_t>;
  requires !IsResponse(T::kCommandId);
  { command.Encode(output) } noexcept -> std::same_as<std::size_t>;
  { T::Decode(input) } noexcept -> std::same_as<std::optional<T>>;
};

template <Command T>
inline constexpr std::size_t kMaxPacketLength{
  kHeaderLength + T::kMaxPayloadLength
};

template <Command T, std::size_t N>
  requires(N >= kHeaderLength)
[[nodiscard]] constexpr std::size_t EncodePacket(
  std::array<std::uint8_t, N>& buffer,
  PacketId id,
  std::uint8_t group,
  const T& command
) noexcept {
  const HeaderDescriptor header{
    .packet_id = id,
    .group_id = group,
    .command_id = T::kCommandId,
  };

  std::span bytes{buffer};
  const auto size{command.Encode(bytes.template subspan<kHeaderLength>())};
  // Ping is the only command with an empty payload.
  if (size == 0 && T::kMaxPayloadLength != 0) {
    return 0;
  }
  EncodeHeader(bytes.template first<kHeaderLength>(), header);
  return kHeaderLength + size;
}

}  // namespace protocol
