#pragma once

#include <algorithm>
#include <array>
#include <ranges>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "animation/timeline.hpp"
#include "control/live_mapping.hpp"
#include "control/parameter_state.hpp"
#include "control/signal_store.hpp"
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

    for (auto&& [parameter, descriptor] :
         std::views::zip(parameters_, detail::kParameters)) {
      if (!Contains(update.mask(), descriptor.parameter)) {
        continue;
      }

      const auto& instruction{update.instruction(descriptor.parameter)};

      parameter.Apply(instruction, now, signals_, cache);
    }
  }

  constexpr void SetSignal(
    control::SignalId id,
    control::SignalValue value,
    animation::Timestamp now
  ) noexcept {
    if (!signals_.Set(id, value)) {
      return;
    }

    for (auto& parameter : parameters_) {
      parameter.OnSignal(id, now);
    }
  }

  [[nodiscard]] constexpr State StateAt(
    animation::Timestamp now
  ) const noexcept {
    State state{};
    animation::EasingCache cache{};

    for (auto&& [parameter, descriptor] :
         std::views::zip(parameters_, detail::kParameters)) {
      state.*descriptor.member = parameter.ValueAt(now, signals_, cache);
    }

    return state;
  }

  [[nodiscard]] constexpr bool IsAnimating(
    animation::Timestamp now
  ) const noexcept {
    return std::ranges::any_of(parameters_, [now](const auto& parameter) {
      return parameter.IsAnimating(now);
    });
  }

 private:
  control::SignalStore signals_{};
  std::array<control::ParameterState, detail::kParameters.size()> parameters_{};
};

}  // namespace light
