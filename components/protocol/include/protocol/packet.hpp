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
  std::span<std::uint8_t, T::kPayloadLength> output,
  std::span<const std::uint8_t> input
) {
  requires !IsResponse(T::kCommandId);
  { command.Encode(output) } noexcept -> std::same_as<void>;
  { T::Decode(input) } noexcept -> std::same_as<std::optional<T>>;
};

template <Command T>
inline constexpr std::size_t kPacketLength{kHeaderLength + T::kPayloadLength};

template <Command T, std::size_t N>
  requires(N >= kHeaderLength && T::kPayloadLength <= N - kHeaderLength)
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
  EncodeHeader(bytes.template first<kHeaderLength>(), header);
  command.Encode(bytes.template subspan<kHeaderLength, T::kPayloadLength>());

  return kHeaderLength + T::kPayloadLength;
}

}  // namespace protocol
