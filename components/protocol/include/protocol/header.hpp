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
  Ping = 0x00,
  GetState = 0x01,
  GetConfig = 0x02,
  GetInfo = 0x03,
  LightSet = 0x10,
  LightFadeTo = 0x11,
  LightFadeFromTo = 0x12,
  ResponseOk = 0xF0,
  ResponseUnsupported = 0xF1,
  ResponseInvalidPayload = 0xF2,
};

[[nodiscard]] constexpr bool IsResponse(CommandId id) noexcept {
  return id == CommandId::ResponseOk || id == CommandId::ResponseUnsupported ||
         id == CommandId::ResponseInvalidPayload;
}

[[nodiscard]] constexpr bool IsKnownCommand(CommandId id) noexcept {
  switch (id) {
    case CommandId::Ping:
    case CommandId::GetState:
    case CommandId::GetConfig:
    case CommandId::GetInfo:
    case CommandId::LightSet:
    case CommandId::LightFadeTo:
    case CommandId::LightFadeFromTo:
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
  constexpr HeaderDescriptor descriptor{0xABCD, 255, CommandId::LightSet};
  constexpr auto header{EncodeHeader(descriptor)};
  return header == Header{0xCD, 0xAB, 0xFF, 0x10} &&
         DecodeHeader(header) == descriptor;
}());

static_assert(!DecodeHeader(Header{0, 0, 0, 0xFF}));
static_assert(!DecodeHeader(Header{0, 0, 1, 0xF0}));

}  // namespace protocol
