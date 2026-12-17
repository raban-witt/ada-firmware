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

inline constexpr std::uint8_t kNoGroup{0};
inline constexpr std::uint8_t kBroadcastMac[6]{
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
};

using PacketId = std::uint16_t;

enum class PacketType : std::uint8_t {
  GET = 0,
  SET = 1,
  FADE = 2,
  RESPONSE = 3,
  COUNT,
};

enum class DeviceType : std::uint8_t {
  GENERIC = 0,
  LIGHT = 1,
  COUNT,
};

static_assert(std::to_underlying(PacketType::COUNT) <= 16);
static_assert(std::to_underlying(DeviceType::COUNT) <= 16);

struct HeaderDescriptor {
  PacketId packet_id{};
  PacketType packet_type{};
  std::uint8_t group_id{};
  DeviceType device_type{};

  constexpr bool operator==(const HeaderDescriptor &) const = default;
};

inline constexpr std::size_t kHeaderLength{4};
using Header = std::array<std::uint8_t, kHeaderLength>;

constexpr void
EncodeHeader(const HeaderDescriptor &descriptor,
             std::span<std::uint8_t, kHeaderLength> header) noexcept {
  assert(descriptor.packet_type < PacketType::COUNT);
  assert(descriptor.device_type < DeviceType::COUNT);

  WriteUint16LE(header, 0, descriptor.packet_id);
  header[2] = descriptor.group_id;
  header[3] = PackNibbles(std::to_underlying(descriptor.packet_type),
                          std::to_underlying(descriptor.device_type));
}

[[nodiscard]] constexpr Header
EncodeHeader(const HeaderDescriptor &descriptor) noexcept {
  Header header{};
  EncodeHeader(descriptor, header);
  return header;
}

[[nodiscard]] constexpr std::uint8_t
ExtractGroupId(std::span<const std::uint8_t, kHeaderLength> header) noexcept {
  return header[2];
}

[[nodiscard]] constexpr std::optional<HeaderDescriptor>
DecodeHeader(std::span<const std::uint8_t, kHeaderLength> header) noexcept {
  const auto packet_type{static_cast<PacketType>(HighNibble(header[3]))};
  const auto device_type{static_cast<DeviceType>(LowNibble(header[3]))};

  if (packet_type >= PacketType::COUNT || device_type >= DeviceType::COUNT) {
    return std::nullopt;
  }

  return HeaderDescriptor{
      .packet_id = ReadUint16LE(header, 0),
      .packet_type = packet_type,
      .group_id = ExtractGroupId(header),
      .device_type = device_type,
  };
}

static_assert([] {
  constexpr HeaderDescriptor descriptor{
      .packet_id = 0xABCD,
      .packet_type = PacketType::FADE,
      .group_id = 255,
      .device_type = DeviceType::LIGHT,
  };
  constexpr auto header{EncodeHeader(descriptor)};
  return header == Header{0xCD, 0xAB, 0xFF, 0x21} &&
         DecodeHeader(header) == descriptor;
}());

static_assert(!DecodeHeader(Header{0x00, 0x00, 0x00, 0xF0}));
static_assert(!DecodeHeader(Header{0x00, 0x00, 0x00, 0x0F}));

} // namespace protocol
