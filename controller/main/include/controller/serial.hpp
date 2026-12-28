#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "protocol/serialization.hpp"

namespace controller::serial {

using Bytes = std::span<const std::uint8_t>;
inline constexpr std::size_t kMaxPayload{4096};
inline constexpr std::size_t kHeaderLength{5};
inline constexpr std::size_t kOverhead{kHeaderLength + sizeof(std::uint32_t)};
inline constexpr std::uint8_t kResponseBit{0x80};

// Local USB read policy. These values never appear on the wire.
enum class ReadMode { Blocking, NonBlocking, OneTick };

enum class Command : std::uint8_t {
  Echo = 1,
  Ping = 2,
  PingAll = 3,
  Status = 4,
  // 5 and 7..10 were manual test sequences. Keep them reserved.
  Go = 6,
  Prepare = 11,
  Direct = 12,
  TxTrace = 13,
};

enum class Status : std::uint8_t {
  Ok = 0,
  BroadcastUnconfirmed = 1,
  Idle = 2,
  Preparing = 3,
  Ready = 4,
  Unconfirmed = 5,
  Failed = 6,
  Unknown = 0x80,
  InvalidPayload,
  Busy,
  NoTarget,
  Discovery,
  Session,
  Cooldown,
  Cue,
  Send,
  RadioFault,
};

struct Frame {
  std::uint8_t opcode;
  std::uint32_t id;
  Bytes payload;
};

// CRC-32/ISO-HDLC, identical to zlib.crc32.
[[nodiscard]] constexpr std::uint32_t Crc32(
  Bytes bytes, std::uint32_t previous = 0
) noexcept {
  std::uint32_t crc{~previous};
  for (auto byte : bytes) {
    crc ^= byte;
    for (unsigned bit{}; bit < 8; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
    }
  }
  return ~crc;
}

[[nodiscard]] constexpr std::size_t MaxFrameSize(std::size_t payload) noexcept {
  const auto raw{kOverhead + payload};
  return raw + raw / 254 + 2;
}

// Include the trailing delimiter. No heap allocation or partial output.
[[nodiscard]] constexpr std::size_t Encode(
  std::span<std::uint8_t> output, Frame frame
) noexcept {
  if (frame.payload.size() > kMaxPayload ||
      output.size() < MaxFrameSize(frame.payload.size())) {
    return 0;
  }
  std::array<std::uint8_t, kHeaderLength> header{frame.opcode};
  protocol::WriteUint32LE(header, 1, frame.id);
  std::size_t code{};
  std::size_t end{1};
  const auto append{[&](Bytes bytes) {
    for (auto byte : bytes) {
      if (byte != 0) {
        output[end++] = byte;
        if (end - code < 255) {
          continue;
        }
      }
      output[code] = static_cast<std::uint8_t>(end - code);
      code = end++;
    }
  }};
  append(header);
  append(frame.payload);
  std::array<std::uint8_t, 4> checksum{};
  protocol::WriteUint32LE(checksum, 0, Crc32(frame.payload, Crc32(header)));
  append(checksum);
  output[code] = static_cast<std::uint8_t>(end - code);
  output[end++] = 0;
  return end;
}

// The input excludes the delimiter. COBS decoding never overtakes the read cursor.
[[nodiscard]] constexpr std::optional<Frame> Decode(
  std::span<std::uint8_t> bytes
) noexcept {
  std::size_t end{};
  for (std::size_t i{}; i < bytes.size();) {
    const auto code{bytes[i++]};
    if (!code || code - 1u > bytes.size() - i) {
      return {};
    }
    for (unsigned n{1}; n < code; ++n) {
      const auto byte{bytes[i++]};
      if (!byte) {
        return {};
      }
      bytes[end++] = byte;
    }
    if (code != 255 && i < bytes.size()) {
      bytes[end++] = 0;
    }
  }
  if (end < kOverhead || end > kOverhead + kMaxPayload) {
    return {};
  }
  const auto body{bytes.first(end - sizeof(std::uint32_t))};
  if (protocol::ReadUint32LE(bytes, body.size()) != Crc32(body)) {
    return {};
  }
  return Frame{
    body[0], protocol::ReadUint32LE(body, 1), body.subspan(kHeaderLength)
  };
}

// The returned payload borrows storage until the next Push().
class Reader {
 public:
  [[nodiscard]] std::optional<Frame> Push(std::uint8_t byte) noexcept {
    if (byte) {
      if (size_ < buffer_.size()) {
        buffer_[size_++] = byte;
      } else {
        overflow_ = true;
      }
      return {};
    }
    const auto size{std::exchange(size_, 0)};
    if (std::exchange(overflow_, false) || !size) {
      return {};
    }
    return Decode(std::span{buffer_}.first(size));
  }

 private:
  std::array<std::uint8_t, MaxFrameSize(kMaxPayload) - 1> buffer_{};
  std::size_t size_{};
  bool overflow_{};
};

}  // namespace controller::serial
