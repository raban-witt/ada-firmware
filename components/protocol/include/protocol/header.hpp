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

enum class CommandId : std::uint8_t {
  // System
  Ping = 0x00,
  GetInfo = 0x01,
  GetConfig = 0x02,
  GetState = 0x03,

  // Direct control
  Direct = 0x10,
  Signal = 0x11,

  // Cue control
  Prepare = 0x20,
  Go = 0x21,

  // Responses
  ResponseOk = 0xF0,
  ResponseUnsupported = 0xF1,
  ResponseInvalidPayload = 0xF2,
  ResponseConflict = 0xF3,
};

[[nodiscard]] constexpr bool IsResponse(CommandId id) noexcept {
  return id >= CommandId::ResponseOk && id <= CommandId::ResponseConflict;
}

struct Header {
  static constexpr std::size_t kLength{4};

  using Bytes = std::array<std::uint8_t, kLength>;
  using View = std::span<const std::uint8_t, kLength>;

  PacketId packet_id{};
  std::uint8_t group_id{kNoGroup};
  CommandId command_id{};

  constexpr bool operator==(const Header&) const = default;

  constexpr void Encode(std::span<std::uint8_t, kLength> bytes) const noexcept {
    assert(!IsResponse(command_id) || group_id == kNoGroup);

    WriteUint16LE(bytes, 0, packet_id);
    bytes[2] = group_id;
    bytes[3] = std::to_underlying(command_id);
  }

  [[nodiscard]] constexpr Bytes Encode() const noexcept {
    Bytes bytes{};
    Encode(bytes);
    return bytes;
  }

  [[nodiscard]] static constexpr std::optional<Header> Decode(
    View bytes
  ) noexcept {
    const auto id{static_cast<CommandId>(bytes[3])};
    const auto group{bytes[2]};

    // Dispatch decides which request IDs the application supports.
    if (IsResponse(id) && group != kNoGroup) {
      return std::nullopt;
    }

    return Header{
      .packet_id = ReadUint16LE(bytes, 0),
      .group_id = group,
      .command_id = id,
    };
  }
};

}  // namespace protocol
