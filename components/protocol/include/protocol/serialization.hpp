#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

namespace protocol {
[[nodiscard]] constexpr std::uint16_t
ReadUint16LE(std::span<const std::uint8_t> bytes, std::size_t offset) noexcept {
  assert(offset < bytes.size() && bytes.size() - offset >= 2);
  return static_cast<std::uint16_t>(bytes[offset] | (bytes[offset + 1] << 8));
}

constexpr void WriteUint16LE(
  std::span<std::uint8_t> bytes,
  std::size_t offset,
  std::uint16_t value
) noexcept {
  assert(offset < bytes.size() && bytes.size() - offset >= 2);
  bytes[offset] = static_cast<std::uint8_t>(value);
  bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
}

[[nodiscard]] constexpr std::uint32_t
ReadUint32LE(std::span<const std::uint8_t> bytes, std::size_t offset) noexcept {
  const std::uint32_t low{ReadUint16LE(bytes, offset)};
  const std::uint32_t high{ReadUint16LE(bytes, offset + 2)};
  return low | (high << 16);
}

constexpr void WriteUint32LE(
  std::span<std::uint8_t> bytes,
  std::size_t offset,
  std::uint32_t value
) noexcept {
  WriteUint16LE(bytes, offset, static_cast<std::uint16_t>(value));
  WriteUint16LE(bytes, offset + 2, static_cast<std::uint16_t>(value >> 16));
}

}  // namespace protocol
