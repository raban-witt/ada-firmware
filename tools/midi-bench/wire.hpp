#pragma once

#include <array>
#include <cstdint>

namespace bench {
using Byte = std::uint8_t;
using Packet = std::array<Byte, 4>;

// Control and reports use disjoint CCs on channel 15. Only one probe in flight.
constexpr Byte kControl = 0xBE;
constexpr Byte kEcho = 20, kThrough = 21, kClip = 22, kLearn = 23, kPing = 24;
constexpr Byte kReport = 80;
constexpr Byte kTrigger = 0x9F;  // Channel 16
constexpr Byte kReturn = 0x9D;   // Channel 14
constexpr Byte kCue = 0x91;      // Channel 2
constexpr int kTimeout = 500000;
constexpr int kTxError = kTimeout + 1;
constexpr int kWrongNote = kTimeout + 2;
constexpr int kReady = kTimeout + 3;
constexpr Byte trigger(Byte token) { return 96 + (token & 1); }

constexpr Packet control(Byte code, Byte value) {
  return {0x0B, kControl, code, value};
}

struct Probe {
  Byte mode;
  Byte token;

  constexpr Byte status() const {
    return mode == kClip ? kCue : mode == kThrough ? kReturn : kTrigger;
  }
  constexpr Byte note() const {
    return mode == kClip ? 60 + (token & 1) : trigger(token);
  }
  constexpr bool relevant(const Packet& p) const {
    return (p[0] & 15) == 9 && p[1] == status() && p[3] != 0;
  }
};

constexpr auto report(Byte token, int us) {
  return std::array{
    control(kReport, token), control(kReport + 1, us & 127),
    control(kReport + 2, (us >> 7) & 127), control(kReport + 3, (us >> 14) & 127)
  };
}

struct Decoder {
  int next{};
  int value{};
  bool feed(Byte cc, Byte data, Byte token) {
    if (cc == kReport) {
      next = data == token ? 1 : 0;
      value = 0;
    } else if (next && cc == kReport + next) {
      value |= static_cast<int>(data) << (7 * (next - 1));
      if (++next == 4) {
        next = 0;
        return true;
      }
    } else {
      next = 0;
    }
    return false;
  }
};
}  // namespace bench
