#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "protocol/serialization.hpp"

namespace protocol {

using PacketId = std::uint16_t;
inline constexpr std::uint8_t kNoGroup{0};
inline constexpr std::size_t kHeaderLength{4};
using Header = std::array<std::uint8_t, kHeaderLength>;
using HeaderView = std::span<const std::uint8_t, kHeaderLength>;

enum class CommandId : std::uint8_t {
  Ping = 0x00,
  GetState = 0x01,
  GetConfig = 0x02,
  GetInfo = 0x03,
  // Retired fixed layouts: 0x10-0x12 and 0x20.
  LightUpdate = 0x13,
  Go = 0x21,
  Prepare = 0x22,  // Retired unicast envelope. Never dispatch as 0x23.
  AddressedPrepare = 0x23,
  ResponseOk = 0xF0,
  ResponseUnsupported = 0xF1,
  ResponseInvalidPayload = 0xF2,
  ResponseConflict = 0xF3,
};

[[nodiscard]] constexpr bool IsResponse(CommandId id) noexcept {
  return id == CommandId::ResponseOk || id == CommandId::ResponseUnsupported ||
         id == CommandId::ResponseInvalidPayload ||
         id == CommandId::ResponseConflict;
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
  HeaderView header
) noexcept {
  const auto id{static_cast<CommandId>(header[3])};
  const auto group{ExtractGroupId(header)};
  // Dispatch decides which request IDs the application supports.
  if (IsResponse(id) && group != kNoGroup) {
    return std::nullopt;
  }

  return HeaderDescriptor{
    .packet_id = ReadUint16LE(header, 0),
    .group_id = group,
    .command_id = id,
  };
}

}  // namespace protocol
