#pragma once

#include <algorithm>
#include <array>
#include <ranges>
#include <variant>

#include "animation/fade.hpp"
#include "light/detail/parameter_descriptor.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"
#include "light/update.hpp"

namespace light {

class Engine {
 public:
  constexpr Engine() noexcept {
    Set(Parameter::All, State{});
  }

  constexpr void Set(Parameter mask, const State& state) noexcept {
    Update update{};
    update.Set(mask, state);
    Apply(update, 0);
  }

  constexpr void To(
    Parameter mask,
    const State& to,
    animation::Duration duration,
    animation::Easing easing,
    animation::Timestamp now
  ) noexcept {
    Update update{};
    update.To(mask, to, duration, easing);
    Apply(update, now);
  }

  constexpr void FromTo(
    Parameter mask,
    const State& from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing,
    animation::Timestamp now
  ) noexcept {
    Update update{};
    update.FromTo(mask, from, to, duration, easing);
    Apply(update, now);
  }

  constexpr void
  Apply(const Update& update, animation::Timestamp now) noexcept {
    animation::EasingCache cache{};

    for (auto&& [fade, descriptor] :
         std::views::zip(fades_, detail::kParameters)) {
      if (!Contains(update.mask(), descriptor.parameter)) {
        continue;
      }

      const auto& instruction{update.instruction(descriptor.parameter)};

      if (std::holds_alternative<Hold>(instruction)) {
        fade = animation::Fade{.to = fade.ValueAt(now, cache)};

        continue;
      }

      const auto& transition{std::get<Transition>(instruction)};

      if (transition.duration == 0) {
        fade = animation::Fade{.to = transition.to};
        continue;
      }

      // Sample the current value at apply time for To().
      fade = animation::Fade{
        .timeline =
          {.start = now,
           .duration = transition.duration,
           .easing = animation::ResolveEasing(transition.easing)},
        .from = transition.from ? *transition.from : fade.ValueAt(now, cache),
        .to = transition.to,
      };
    }
  }

  [[nodiscard]] constexpr State StateAt(
    animation::Timestamp now
  ) const noexcept {
    State state{};
    animation::EasingCache cache{};

    for (auto&& [fade, descriptor] :
         std::views::zip(fades_, detail::kParameters)) {
      state.*descriptor.member = fade.ValueAt(now, cache);
    }

    return state;
  }

  [[nodiscard]] constexpr bool IsAnimating(
    animation::Timestamp now
  ) const noexcept {
    return std::ranges::any_of(fades_, [now](const auto& fade) {
      return !fade.timeline.IsFinished(now);
    });
  }

 private:
  std::array<animation::Fade, detail::kParameters.size()> fades_{};
};

}  // namespace light
