#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

#include "animation/timing.hpp"
#include "control/timeline.hpp"
#include "controller/midi.hpp"
#include "espnow/types.hpp"
#include "light/parameter.hpp"
#include "light/profile.hpp"
#include "light/state.hpp"
#include "light/update.hpp"

namespace controller {

inline constexpr espnow::MacAddress kAthom{0x10, 0x00, 0x3B, 0xDB, 0x82, 0xC9};

inline constexpr std::uint8_t kSignalChannelIndex{0};   // Channel 1 in Ableton
inline constexpr std::uint8_t kCueChannelIndex{1};      // Channel 2 in Ableton
inline constexpr std::uint8_t kPrepareChannelIndex{2};  // Channel 3 in Ableton

inline constexpr std::uint8_t kMicSyncNote{64};

namespace detail {

struct Preset {
  std::uint8_t note;
  light::State state{};
  animation::Duration duration{};
};

inline constexpr animation::Duration kFadeDuration{2'000'000};  // 2 seconds

inline constexpr std::array kPresets{
  Preset{60, {.white = light::kMaxIntensity}},
  Preset{61, {.blue = light::kMaxIntensity}, kFadeDuration},
  Preset{62, {.red = light::kMaxIntensity}, kFadeDuration},
  Preset{63, {.green = light::kMaxIntensity}},
  Preset{kMicSyncNote, {.white = light::kMaxIntensity, .brightness = 0}},
  Preset{65, {.white = light::kMaxIntensity, .temperature = 6500}},
  Preset{66},
};

}  // namespace detail

[[nodiscard]] constexpr std::optional<light::Update> PresetFor(
  std::uint8_t note
) noexcept {
  const auto preset{
    std::ranges::find(detail::kPresets, note, &detail::Preset::note)
  };
  if (preset == detail::kPresets.end()) {
    return std::nullopt;
  }

  light::Update update{};
  for (const auto& descriptor : light::Profile::kParameters) {
    const auto timeline = control::MakeTimeline({
      {.duration = preset->duration, .to = preset->state.*descriptor.member},
    });

    if (!update.Assign(descriptor.parameter, timeline)) {
      return std::nullopt;
    }
  }

  return update;
}

static_assert(
  [] {
    for (const auto& preset : detail::kPresets) {
      if (preset.note >= (1u << midi::kBitsPerDataByte)) {
        return false;
      }

      if (std::ranges::count(
            detail::kPresets,
            preset.note,
            &detail::Preset::note
          ) != 1) {
        return false;
      }

      const auto update{PresetFor(preset.note)};

      if (!update || update->mask() != light::Parameter::All) {
        return false;
      }
    }

    return true;
  }(),
  "Invalid MIDI preset"
);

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
