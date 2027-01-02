#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "protocol/header.hpp"

namespace protocol {

template <typename T>
concept Command = requires(const T& command, std::span<std::uint8_t> output) {
  { T::kCommandId } -> std::convertible_to<CommandId>;
  requires !IsResponse(T::kCommandId);
  {
    command.Encode(output)
  } noexcept -> std::same_as<std::optional<std::size_t>>;
};

template <Command T>
[[nodiscard]] constexpr std::optional<std::size_t> EncodePacket(
  std::span<std::uint8_t> bytes,
  PacketId id,
  std::uint8_t group,
  const T& command
) noexcept {
  if (bytes.size() < Header::kLength) {
    return std::nullopt;
  }

  const auto payload{bytes.subspan<Header::kLength>()};
  const auto size{command.Encode(payload)};

  if (!size || *size > payload.size()) {
    return std::nullopt;
  }

  const Header header{
    .packet_id = id,
    .group_id = group,
    .command_id = T::kCommandId,
  };

  header.Encode(bytes.first<Header::kLength>());
  return Header::kLength + *size;
}

}  // namespace protocol
