#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace protocol {

inline constexpr std::uint8_t kNoGroup{0};
inline constexpr std::uint8_t kBroadcastMac[6]{
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
};
inline constexpr std::uint8_t kMaxPacketID{15};

enum class PacketType : uint8_t {
  GET = 0,
  SET = 1,
  FADE = 2,
  RESPONSE = 3,
  COUNT,
};

static_assert(std::to_underlying(PacketType::COUNT) <= 16);

struct HeaderDescriptor {
  std::uint8_t packet_id{};
  PacketType packet_type{};
  std::uint8_t group_id{};
  std::uint8_t device_type{};
  std::uint8_t subtype{};

  constexpr bool operator==(const HeaderDescriptor &) const = default;
};

constexpr int kHeaderLength{3};
using Header = std::array<std::uint8_t, kHeaderLength>;

constexpr void
EncodeHeader(const HeaderDescriptor &descriptor,
             std::span<std::uint8_t, kHeaderLength> header) noexcept {
  assert(descriptor.packet_type < PacketType::COUNT);
  assert(descriptor.packet_id <= kMaxPacketID);
  assert(descriptor.device_type < 16);
  assert(descriptor.subtype < 16);

  header[0] = ((descriptor.packet_id << 4) & 0b1111'0000) |
              (std::to_underlying(descriptor.packet_type) & 0b0000'1111);
  header[1] = descriptor.group_id;
  header[2] = ((descriptor.device_type << 4) & 0b1111'0000) |
              (descriptor.subtype & 0b0000'1111);
}

[[nodiscard]] constexpr Header
EncodeHeader(const HeaderDescriptor &descriptor) noexcept {
  Header header{};
  EncodeHeader(descriptor, header);
  return header;
}

[[nodiscard]] constexpr std::uint8_t
ExtractGroupId(std::span<const std::uint8_t, kHeaderLength> header) noexcept {
  return header[1];
}

[[nodiscard]] constexpr std::optional<HeaderDescriptor>
DecodeHeader(std::span<const std::uint8_t, kHeaderLength> header) noexcept {
  const auto packet_type{static_cast<PacketType>(header[0] & 0b0000'1111)};

  if (packet_type >= PacketType::COUNT) {
    return std::nullopt;
  }

  return HeaderDescriptor{
      .packet_id = static_cast<std::uint8_t>(header[0] >> 4),
      .packet_type = packet_type,
      .group_id = ExtractGroupId(header),
      .device_type = static_cast<std::uint8_t>(header[2] >> 4),
      .subtype = static_cast<std::uint8_t>(header[2] & 0b0000'1111),
  };
}

static_assert([] {
  constexpr HeaderDescriptor descriptor{
      .packet_id = 15,
      .packet_type = PacketType::FADE,
      .group_id = 255,
      .device_type = 15,
      .subtype = 15,
  };

  constexpr auto header = EncodeHeader(descriptor);

  return header == Header{0xF2, 0xFF, 0xFF} &&
         DecodeHeader(header) == descriptor;
}());

} // namespace protocol
