#pragma once

#include <cstdint>
#include <optional>

#include "controller/midi.hpp"
#include "espnow/types.hpp"
#include "light/update.hpp"

namespace controller {

inline constexpr espnow::MacAddress kAthom{0x10, 0x00, 0x3B, 0xDB, 0x82, 0xC9};

inline constexpr std::uint8_t kSignalChannelIndex{0};   // Channel 1 in Ableton
inline constexpr std::uint8_t kCueChannelIndex{1};      // Channel 2 in Ableton
inline constexpr std::uint8_t kPrepareChannelIndex{2};  // Channel 3 in Ableton

inline constexpr std::uint8_t kMicSyncNote{64};

[[nodiscard]] constexpr std::optional<light::Update> PresetFor(
  std::uint8_t note
) noexcept {
  constexpr animation::Duration kFadeDuration{2'000'000};  // 2 seconds

  light::Update update;

  switch (note) {
    case kMicSyncNote:
      update.Set(
        light::Parameter::All,
        {.white = light::kMaxIntensity, .temperature = 3000, .brightness = 0}
      );
      break;

    case 60:
      update.Set(
        light::Parameter::All,
        {.white = light::kMaxIntensity, .temperature = 3000}
      );
      break;

    case 61:
      update.To(
        light::Parameter::All,
        {.blue = light::kMaxIntensity},
        kFadeDuration,
        animation::Easing::Linear
      );
      break;

    case 62:
      update.To(
        light::Parameter::All,
        {.red = light::kMaxIntensity},
        kFadeDuration,
        animation::Easing::Linear
      );
      break;

    case 63:
      update.Set(light::Parameter::All, {.green = light::kMaxIntensity});
      break;

    case 65:
      update.Set(
        light::Parameter::All,
        {.white = light::kMaxIntensity, .temperature = 6500}
      );
      break;

    case 66:
      update.Set(light::Parameter::All, {});
      break;

    default:
      return std::nullopt;
  }

  return update;
}

[[nodiscard]] constexpr light::Update BrightnessUpdate(
  std::uint16_t pitch_bend
) noexcept {
  const light::Intensity brightness{static_cast<light::Intensity>(
    pitch_bend * light::kMaxIntensity / midi::kMaxPitchBend
  )};

  light::Update update;
  update.Set(light::Parameter::Brightness, {.brightness = brightness});
  return update;
}
}  // namespace controller
