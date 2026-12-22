#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <ranges>

#include "animation/fade.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"

namespace light {

class Engine {
 public:
  constexpr Engine() noexcept {
    Set(Parameter::All, State{});
  }

  constexpr void Set(Parameter mask, const State& state) noexcept {
    Apply(mask, nullptr, state, 0, animation::Easing::Linear, 0);
  }

  constexpr void To(
    Parameter mask,
    const State& to,
    animation::Duration duration,
    animation::Easing easing,
    animation::Timestamp now
  ) noexcept {
    Apply(mask, nullptr, to, duration, easing, now);
  }

  constexpr void FromTo(
    Parameter mask,
    const State& from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing,
    animation::Timestamp now
  ) noexcept {
    Apply(mask, &from, to, duration, easing, now);
  }

  [[nodiscard]] constexpr State StateAt(
    animation::Timestamp now
  ) const noexcept {
    State state{};
    animation::EasingCache cache{};

    for (auto&& [fade, descriptor] : std::views::zip(fades_, kParameters)) {
      state.*descriptor.member = fade.ValueAt(now, cache);
    }

    return state;
  }

  [[nodiscard]] constexpr bool IsAnimating(
    animation::Timestamp now
  ) const noexcept {
    return std::ranges::any_of(fades_, [now](const auto& fade) {
      return !fade.IsFinished(now);
    });
  }

 private:
  struct ParameterDescriptor {
    Parameter parameter;
    std::uint16_t State::* member;
  };

  static constexpr std::array kParameters{
    ParameterDescriptor{Parameter::Red, &State::red},
    ParameterDescriptor{Parameter::Green, &State::green},
    ParameterDescriptor{Parameter::Blue, &State::blue},
    ParameterDescriptor{Parameter::White, &State::white},
    ParameterDescriptor{Parameter::Temperature, &State::temperature},
    ParameterDescriptor{Parameter::Brightness, &State::brightness},
  };

  constexpr void Apply(
    Parameter mask,
    const State* from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing,
    animation::Timestamp now
  ) noexcept {
    assert(IsValidMask(mask));

    const auto function{animation::ResolveEasing(easing)};

    animation::EasingCache cache{};

    for (auto&& [fade, descriptor] : std::views::zip(fades_, kParameters)) {
      const auto& [parameter, member]{descriptor};

      if (!Contains(mask, parameter)) {
        continue;
      }

      if (duration == 0) {
        fade = animation::Fade{
          .to = to.*member,
        };

        continue;
      }

      fade = animation::Fade{
        .start = now,
        .duration = duration,
        .from = from ? from->*member : fade.ValueAt(now, cache),
        .to = to.*member,
        .easing = function,
      };
    }
  }

  std::array<animation::Fade, kParameters.size()> fades_{};
};

}  // namespace light
