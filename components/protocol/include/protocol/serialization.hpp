#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

namespace protocol {

[[nodiscard]] constexpr std::uint8_t HighNibble(std::uint8_t byte) noexcept {
  return byte >> 4;
}

[[nodiscard]] constexpr std::uint8_t LowNibble(std::uint8_t byte) noexcept {
  return byte & 0x0F;
}

[[nodiscard]] constexpr std::uint8_t PackNibbles(std::uint8_t high,
                                                 std::uint8_t low) noexcept {
  assert(high < 16 && low < 16);
  return static_cast<std::uint8_t>((high << 4) | (low & 0x0F));
}

[[nodiscard]] constexpr std::uint16_t
ReadUint16LE(std::span<const std::uint8_t> bytes, std::size_t offset) noexcept {
  assert(offset < bytes.size() && bytes.size() - offset >= 2);
  return static_cast<std::uint16_t>(bytes[offset] | (bytes[offset + 1] << 8));
}

constexpr void WriteUint16LE(std::span<std::uint8_t> bytes, std::size_t offset,
                             std::uint16_t value) noexcept {
  assert(offset < bytes.size() && bytes.size() - offset >= 2);
  bytes[offset] = static_cast<std::uint8_t>(value);
  bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
}

static_assert(HighNibble(0xAB) == 0x0A);
static_assert(LowNibble(0xAB) == 0x0B);
static_assert(PackNibbles(0x0A, 0x0B) == 0xAB);

static_assert([] {
  std::array<std::uint8_t, 3> bytes{};
  WriteUint16LE(bytes, 1, 0xABCD);
  return bytes[0] == 0 && bytes[1] == 0xCD && bytes[2] == 0xAB &&
         ReadUint16LE(bytes, 1) == 0xABCD;
}());

} // namespace protocol
