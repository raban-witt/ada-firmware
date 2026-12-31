#pragma once

#include <algorithm>
#include <array>
#include <ranges>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "animation/timeline.hpp"
#include "control/bitmask.hpp"
#include "control/live_mapping.hpp"
#include "control/parameter_state.hpp"
#include "control/profile.hpp"
#include "control/signal_store.hpp"
#include "control/update.hpp"

namespace control {

template <Profile P>
class Engine {
  using Parameter = typename P::Parameter;
  using State = typename P::State;

 public:
  constexpr Engine() noexcept {
    // Defaults apply even to parameters that do not accept Set commands.
    const State defaults{};
    for (auto&& [parameter, descriptor] :
         std::views::zip(parameters_, P::kParameters)) {
      parameter.Reset(defaults.*descriptor.member);
    }
  }

  constexpr bool Set(Parameter mask, const State& state) noexcept {
    Update<P> update{};
    if (!update.Set(mask, state)) {
      return false;
    }
    Apply(update, 0);
    return true;
  }

  constexpr bool To(
    Parameter mask,
    const State& to,
    animation::Duration duration,
    animation::Easing easing,
    animation::Timestamp now
  ) noexcept {
    Update<P> update{};
    if (!update.To(mask, to, duration, easing)) {
      return false;
    }
    Apply(update, now);
    return true;
  }

  constexpr bool FromTo(
    Parameter mask,
    const State& from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing,
    animation::Timestamp now
  ) noexcept {
    Update<P> update{};
    if (!update.FromTo(mask, from, to, duration, easing)) {
      return false;
    }
    Apply(update, now);
    return true;
  }

  constexpr void
  Apply(const Update<P>& update, animation::Timestamp now) noexcept {
    animation::EasingCache cache{};

    for (auto&& [parameter, descriptor] :
         std::views::zip(parameters_, P::kParameters)) {
      if (!Contains(update.mask(), descriptor.parameter)) {
        continue;
      }

      const auto& instruction{update.instruction(descriptor.parameter)};

      parameter.Apply(instruction, now, signals_, cache);
    }
  }

  constexpr void
  SetSignal(SignalId id, SignalValue value, animation::Timestamp now) noexcept {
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
         std::views::zip(parameters_, P::kParameters)) {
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
  SignalStore signals_{};
  std::array<ParameterState, P::kParameters.size()> parameters_{};
};

}  // namespace control
