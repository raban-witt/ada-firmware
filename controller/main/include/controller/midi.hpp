#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <variant>

namespace controller::midi {

// USB-MIDI 1.0 Event Packet.
using Packet = std::array<std::uint8_t, 4>;

enum class WaitMode {
  Blocking,
  NonBlocking,
  OneTick
};

// USB-MIDI header: Cable Number (high nibble), CIN (low nibble).
inline constexpr std::uint8_t kCinMask{0b0000'1111};

// MIDI channel voice status: message type (high nibble),
// zero-based channel index (low nibble).
inline constexpr std::uint8_t kChannelMask{0b0000'1111};

// USB-MIDI 1.0 Code Index Numbers.
inline constexpr std::uint8_t kCinNoteOn{0x09};
inline constexpr std::uint8_t kCinPitchBend{0x0E};

// MIDI data bytes reserve the most significant bit for status detection.
inline constexpr std::uint8_t kBitsPerDataByte{7};

// Pitch bend combines two 7-bit data bytes into a 14-bit value.
inline constexpr std::uint16_t kMaxPitchBend{
  (1u << (2 * kBitsPerDataByte)) - 1
};

struct NoteOn {
  std::uint8_t channel;
  std::uint8_t note;
};

struct PitchBend {
  std::uint8_t channel;
  std::uint16_t value;
};

using Message = std::variant<NoteOn, PitchBend>;

[[nodiscard]] constexpr std::optional<Message> Decode(
  const Packet& packet
) noexcept {
  const auto [header, status, data1, data2] = packet;

  const auto channel{static_cast<std::uint8_t>(status & kChannelMask)};

  switch (header & kCinMask) {
    case kCinNoteOn:
      // data1: note number, data2: velocity.
      // Note On with zero velocity is equivalent to Note Off.
      if (data2 != 0) {
        return NoteOn{channel, data1};
      }
      break;

    case kCinPitchBend:
      // data1: least significant 7 bits, data2: most significant 7 bits.
      return PitchBend{
        channel,
        static_cast<std::uint16_t>((data2 << kBitsPerDataByte) | data1)
      };
  }

  return std::nullopt;
}

}  // namespace controller::midi
