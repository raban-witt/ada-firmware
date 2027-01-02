#pragma once

#include <cstdint>
#include <optional>

#include "animation/timing.hpp"
#include "control/timeline.hpp"
#include "controller/midi.hpp"
#include "espnow/types.hpp"
#include "light/profile.hpp"
#include "light/state.hpp"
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

  light::State state{};
  animation::Duration duration{};

  switch (note) {
    case kMicSyncNote:
      state.white = light::kMaxIntensity;
      state.brightness = 0;
      break;

    case 60:
      state.white = light::kMaxIntensity;
      break;

    case 61:
      state.blue = light::kMaxIntensity;
      duration = kFadeDuration;
      break;

    case 62:
      state.red = light::kMaxIntensity;
      duration = kFadeDuration;
      break;

    case 63:
      state.green = light::kMaxIntensity;
      break;

    case 65:
      state.white = light::kMaxIntensity;
      state.temperature = 6500;
      break;

    case 66:
      break;

    default:
      return std::nullopt;
  }

  light::Update update{};
  for (const auto& descriptor : light::Profile::kParameters) {
    const auto timeline = control::MakeTimeline({
      {.duration = duration, .to = state.*descriptor.member},
    });
    if (!update.Assign(descriptor.parameter, timeline)) {
      return std::nullopt;
    }
  }

  return update;
}

[[nodiscard]] constexpr light::Update BrightnessUpdate(
  std::uint16_t pitch_bend
) noexcept {
  const light::Intensity brightness{static_cast<light::Intensity>(
    pitch_bend * light::kMaxIntensity / midi::kMaxPitchBend
  )};

  light::Update update{};
  const auto timeline = control::MakeTimeline({{.to = brightness}});
  if (!update.Assign(light::Parameter::Brightness, timeline)) {
    return {};
  }
  return update;
}
}  // namespace controller
