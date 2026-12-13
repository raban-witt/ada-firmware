#pragma once

#include "header.hpp"
#include <optional>
#include <utility>

namespace protocol {

enum class ResponseCode : std::uint8_t {
  OK = 0,
  UNSUPPORTED = 1,
  INVALID_PAYLOAD = 2,
  COUNT,
};

static_assert(std::to_underlying(ResponseCode::COUNT) <= 16);

struct ResponseHeaderDescriptor {
  PacketType request_type{};
  ResponseCode response_code{};

  constexpr bool operator==(const ResponseHeaderDescriptor &) const = default;
};

using ResponseHeader = std::uint8_t;

/*

header[0] = ((descriptor.packet_id << 4) & 0b1111'0000) |
              (std::to_underlying(descriptor.packet_type) & 0b0000'1111);
*/

[[nodiscard]] constexpr ResponseHeader
EncodeResponseHeader(const ResponseHeaderDescriptor &descriptor) noexcept {
  assert(descriptor.request_type < PacketType::COUNT);
  assert(descriptor.request_type != PacketType::RESPONSE);
  assert(descriptor.response_code < ResponseCode::COUNT);
  return static_cast<ResponseHeader>(
      ((std::to_underlying(descriptor.request_type) << 4) & 0b1111'0000) |
      (std::to_underlying(descriptor.response_code) & 0b0000'1111));
}

[[nodiscard]] constexpr std::optional<ResponseHeaderDescriptor>
DecodeResponseHeader(ResponseHeader header) noexcept {
  const ResponseHeaderDescriptor descriptor{
      .request_type = static_cast<PacketType>(header >> 4),
      .response_code = static_cast<ResponseCode>(header & 0b0000'1111),
  };

  if (descriptor.request_type >= PacketType::COUNT ||
      descriptor.response_code >= ResponseCode::COUNT) {
    return std::nullopt;
  }

  if (descriptor.request_type == PacketType::RESPONSE) {
    return std::nullopt;
  }

  return descriptor;
}

static_assert([] {
  constexpr ResponseHeaderDescriptor descriptor{
      .request_type = PacketType::FADE,
      .response_code = ResponseCode::INVALID_PAYLOAD,
  };

  constexpr auto header{EncodeResponseHeader(descriptor)};

  return header == ResponseHeader{0x22} &&
         DecodeResponseHeader(header) == descriptor;
}());

// Invalid request type.
static_assert(!DecodeResponseHeader(0xF0).has_value());

// Invalid response code.
static_assert(!DecodeResponseHeader(0x0F).has_value());

// Response to a response.
static_assert(!DecodeResponseHeader(0x30).has_value());

} // namespace protocol
