#pragma once

#include "protocol/serialization.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace protocol {

using PacketId = std::uint16_t;
inline constexpr std::uint8_t kNoGroup{0};
inline constexpr std::size_t kHeaderLength{4};
using Header = std::array<std::uint8_t, kHeaderLength>;

enum class CommandId : std::uint8_t {
  PING = 0x00,
  GET_STATE = 0x01,
  GET_CONFIG = 0x02,
  GET_INFO = 0x03,
  LIGHT_SET = 0x10,
  LIGHT_FADE_TO = 0x11,
  LIGHT_FADE_FROM_TO = 0x12,
  RESPONSE_OK = 0xF0,
  RESPONSE_UNSUPPORTED = 0xF1,
  RESPONSE_INVALID_PAYLOAD = 0xF2,
};

[[nodiscard]] constexpr bool IsResponse(CommandId id) noexcept {
  return id == CommandId::RESPONSE_OK ||
         id == CommandId::RESPONSE_UNSUPPORTED ||
         id == CommandId::RESPONSE_INVALID_PAYLOAD;
}

[[nodiscard]] constexpr bool IsKnownCommand(CommandId id) noexcept {
  switch (id) {
    case CommandId::PING:
    case CommandId::GET_STATE:
    case CommandId::GET_CONFIG:
    case CommandId::GET_INFO:
    case CommandId::LIGHT_SET:
    case CommandId::LIGHT_FADE_TO:
    case CommandId::LIGHT_FADE_FROM_TO:
      return true;
    default:
      return IsResponse(id);
  }
}

struct HeaderDescriptor {
  PacketId packet_id{};
  std::uint8_t group_id{};
  CommandId command_id{};

  constexpr bool operator==(const HeaderDescriptor&) const = default;
};

constexpr void EncodeHeader(
  std::span<std::uint8_t, kHeaderLength> header,
  const HeaderDescriptor& descriptor
) noexcept {
  assert(IsKnownCommand(descriptor.command_id));
  assert(!IsResponse(descriptor.command_id) || descriptor.group_id == kNoGroup);

  WriteUint16LE(header, 0, descriptor.packet_id);
  header[2] = descriptor.group_id;
  header[3] = std::to_underlying(descriptor.command_id);
}

[[nodiscard]] constexpr Header EncodeHeader(
  const HeaderDescriptor& descriptor
) noexcept {
  Header header{};
  EncodeHeader(header, descriptor);
  return header;
}

[[nodiscard]] constexpr std::uint8_t ExtractGroupId(
  std::span<const std::uint8_t, kHeaderLength> header
) noexcept {
  return header[2];
}

[[nodiscard]] constexpr std::optional<HeaderDescriptor> DecodeHeader(
  std::span<const std::uint8_t, kHeaderLength> header
) noexcept {
  const auto id{static_cast<CommandId>(header[3])};
  const auto group{ExtractGroupId(header)};
  if (!IsKnownCommand(id) || (IsResponse(id) && group != kNoGroup)) {
    return std::nullopt;
  }

  return HeaderDescriptor{
    .packet_id = ReadUint16LE(header, 0),
    .group_id = group,
    .command_id = id,
  };
}

static_assert([] {
  constexpr HeaderDescriptor descriptor{0xABCD, 255, CommandId::LIGHT_SET};
  constexpr auto header{EncodeHeader(descriptor)};
  return header == Header{0xCD, 0xAB, 0xFF, 0x10} &&
         DecodeHeader(header) == descriptor;
}());

static_assert(!DecodeHeader(Header{0, 0, 0, 0xFF}));
static_assert(!DecodeHeader(Header{0, 0, 1, 0xF0}));

}  // namespace protocol
