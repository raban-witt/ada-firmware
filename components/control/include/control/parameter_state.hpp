#pragma once

#include <cassert>
#include <concepts>
#include <cstdint>
#include <variant>

#include "animation/easing_cache.hpp"
#include "animation/interpolation.hpp"
#include "animation/timing.hpp"
#include "control/instruction.hpp"
#include "control/live_mapping.hpp"
#include "control/timeline.hpp"
#include "control/value_source.hpp"

namespace control {

class ParameterState {
 public:
  constexpr void Reset(std::uint16_t value) noexcept {
    initial_ = ValueSource{value};
    instruction_ = Hold{};
  }

  // The caller supplies a valid instruction normalized by Update::Assign().
  constexpr void Apply(
    const Instruction& instruction,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) noexcept {
    std::visit(
      [&](const auto& value) { ApplyInstruction(value, now, lookup, cache); },
      instruction
    );
  }

  // Called after storing the first value of a signal.
  constexpr void OnFirstSignal(SignalId id, animation::Timestamp now) noexcept {
    auto* live{std::get_if<LiveTransition>(&instruction_)};

    if (live && live->mapping.signal_id == id) {
      // Preserve the original deadline.
      live->duration =
        animation::timing::Remaining(start_, live->duration, now);
      start_ = now;
    }
  }

  [[nodiscard]] constexpr std::uint16_t ValueAt(
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    return std::visit(
      [&](const auto& value) { return ValueAt(value, now, lookup, cache); },
      instruction_
    );
  }

  [[nodiscard]] constexpr bool IsAnimating(
    animation::Timestamp now,
    const SignalLookup auto& lookup
  ) const noexcept {
    return std::visit(
      [&]<typename T>(const T& value) {
        if constexpr (std::same_as<T, Timeline>) {
          return !animation::timing::IsFinished(start_, value.Duration(), now);
        } else if constexpr (std::same_as<T, LiveTransition>) {
          return !animation::timing::IsFinished(start_, value.duration, now) &&
                 lookup(value.mapping.signal_id).has_value();
        } else {
          static_assert(std::same_as<T, Hold>);
          return false;
        }
      },
      instruction_
    );
  }

 private:
  [[nodiscard]] constexpr std::uint16_t InitialValue(
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    const auto value{initial_.ValueAt(lookup, cache)};

    assert(value.has_value());
    return *value;
  }

  [[nodiscard]] constexpr ValueSource CurrentSource(
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    return std::visit(
      [&]<typename T>(const T& value) -> ValueSource {
        if constexpr (std::same_as<T, Hold>) {
          return initial_;
        } else if constexpr (std::same_as<T, LiveTransition>) {
          const auto signal{lookup(value.mapping.signal_id)};

          if (!signal) {
            return initial_;
          }

          if (animation::timing::IsFinished(start_, value.duration, now)) {
            return ValueSource{value.mapping};
          }

          return ValueSource{ValueAt(value, *signal, now, lookup, cache)};
        } else {
          static_assert(std::same_as<T, Timeline>);

          if (animation::timing::Elapsed(start_, now) <
              value.actions.front().start) {
            return initial_;
          }

          return ValueSource{ValueAt(value, now, lookup, cache)};
        }
      },
      instruction_
    );
  }

  constexpr void ApplyInstruction(
    const Timeline& timeline,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) noexcept {
    if (timeline.RequiresInitialValue()) {
      initial_ = CurrentSource(now, lookup, cache);
    }

    instruction_ = timeline;
    start_ = now;
  }

  constexpr void ApplyInstruction(
    const LiveTransition& live,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) noexcept {
    // Capture the current source if fading or waiting for the first signal.
    if (live.duration != 0 || !lookup(live.mapping.signal_id)) {
      initial_ = CurrentSource(now, lookup, cache);
    }

    instruction_ = live;
    start_ = now;
  }

  constexpr void ApplyInstruction(
    const Hold&,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) noexcept {
    Reset(ValueAt(now, lookup, cache));
  }

  [[nodiscard]] constexpr std::uint16_t ValueAt(
    const Timeline& timeline,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    const auto elapsed{animation::timing::Elapsed(start_, now)};
    const auto action_index{timeline.ActionIndexAt(elapsed)};

    if (!action_index) {
      return InitialValue(lookup, cache);
    }

    const auto& action{timeline.actions[*action_index]};
    const auto action_elapsed{elapsed - action.start};

    if (action_elapsed >= action.duration) {
      return action.to;
    }

    const auto from{
      action.from         ? *action.from
      : *action_index > 0 ? timeline.actions[*action_index - 1].to
                          : InitialValue(lookup, cache)
    };

    const auto factor{animation::timing::FactorAt(
      action_elapsed,
      action.duration,
      action.easing,
      cache
    )};

    return animation::Interpolate(from, action.to, factor);
  }

  [[nodiscard]] constexpr std::uint16_t ValueAt(
    const LiveTransition& live,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    const auto signal{lookup(live.mapping.signal_id)};

    return signal ? ValueAt(live, *signal, now, lookup, cache)
                  : InitialValue(lookup, cache);
  }

  [[nodiscard]] constexpr std::uint16_t ValueAt(
    const LiveTransition& live,
    SignalValue signal,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    const auto target{live.mapping.ValueAt(signal, cache)};
    const auto elapsed{animation::timing::Elapsed(start_, now)};

    if (elapsed >= live.duration) {
      return target;
    }

    const auto factor{
      animation::timing::FactorAt(elapsed, live.duration, live.easing, cache)
    };

    return animation::Interpolate(InitialValue(lookup, cache), target, factor);
  }

  [[nodiscard]] constexpr std::uint16_t ValueAt(
    const Hold&,
    animation::Timestamp,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    return InitialValue(lookup, cache);
  }

  animation::Timestamp start_{};
  ValueSource initial_{};
  Instruction instruction_{Hold{}};
};

}  // namespace control
