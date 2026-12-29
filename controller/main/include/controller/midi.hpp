#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace controller::midi {

using Packet = std::array<std::uint8_t, 4>;

inline constexpr std::uint8_t kNoteOff{0x80};
inline constexpr std::uint8_t kNoteOn{0x90};

inline constexpr std::uint8_t kPitchBend{0xE0};
inline constexpr std::uint16_t kMaxPitchBend{16383};

template <std::uint8_t ChannelIndex>
concept ValidChannel = ChannelIndex < 16;

template <std::uint8_t ChannelIndex>
  requires ValidChannel<ChannelIndex>
[[nodiscard]] constexpr std::optional<std::uint8_t> DecodeNoteOn(
  const Packet& packet
) noexcept {
  const auto [_, status, note, velocity] = packet;  // Ignore USB-MIDI header.

  if (status != (kNoteOn | ChannelIndex) || velocity == 0) {
    return std::nullopt;
  }

  return note;
}

template <std::uint8_t ChannelIndex>
  requires ValidChannel<ChannelIndex>
[[nodiscard]] constexpr std::optional<std::uint16_t> DecodePitchBend(
  const Packet& packet
) noexcept {
  const auto [_, status, lsb, msb] = packet;

  if (status != (kPitchBend | ChannelIndex)) {
    return std::nullopt;
  }

  return (msb << 7) | lsb;
}

}  // namespace controller::midi
