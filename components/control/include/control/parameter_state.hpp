#pragma once

#include <cassert>
#include <cstdint>
#include <optional>
#include <variant>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "animation/timeline.hpp"
#include "control/active_transition.hpp"
#include "control/instruction.hpp"
#include "control/live_mapping.hpp"
#include "control/value_source.hpp"

namespace control {

class ParameterState {
 public:
  constexpr void Reset(std::uint16_t value) noexcept {
    transition_ = ActiveTransition{.to = ValueSource{value}};
    waiting_for_.reset();
  }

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

  // The caller must store the signal before notifying the parameter.
  constexpr void OnSignal(SignalId id, animation::Timestamp now) noexcept {
    if (waiting_for_ != id) {
      return;
    }

    auto& timeline{transition_.timeline};

    // Keep the original deadline even if the first signal arrives late.
    timeline.duration = timeline.Remaining(now);
    timeline.start = now;

    waiting_for_.reset();
  }

  [[nodiscard]] constexpr std::uint16_t ValueAt(
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    const auto value{
      waiting_for_ ? transition_.from.ValueAt(lookup, cache)
                   : transition_.ValueAt(now, lookup, cache)
    };

    assert(value.has_value());
    return *value;
  }

  [[nodiscard]] constexpr bool IsAnimating(
    animation::Timestamp now
  ) const noexcept {
    return !waiting_for_ && !transition_.timeline.IsFinished(now);
  }

 private:
  [[nodiscard]] static constexpr animation::Timeline
  MakeTimeline(const auto& transition, animation::Timestamp now) noexcept {
    return {
      .start = now,
      .duration = transition.duration,
      .easing = animation::ResolveEasing(transition.easing)
    };
  }

  [[nodiscard]] constexpr ValueSource CurrentSource(
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    if (waiting_for_) {
      return transition_.from;
    }

    if (transition_.timeline.IsFinished(now)) {
      return transition_.to;
    }

    // Snapshot an interrupted blend so transitions never nest.
    return ValueSource{ValueAt(now, lookup, cache)};
  }

  constexpr void ApplyInstruction(
    const Transition& value,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) noexcept {
    if (value.duration == 0) {
      Reset(value.to);
      return;
    }

    transition_ = ActiveTransition{
      .timeline = MakeTimeline(value, now),
      .from = value.from ? ValueSource{*value.from}
                         : CurrentSource(now, lookup, cache),
      .to = ValueSource{value.to}
    };

    waiting_for_.reset();
  }

  constexpr void ApplyInstruction(
    const LiveTransition& value,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) noexcept {
    const auto id{value.mapping.signal_id};

    transition_ = ActiveTransition{
      .timeline = MakeTimeline(value, now),
      .from = CurrentSource(now, lookup, cache),
      .to = ValueSource{value.mapping}
    };

    waiting_for_ = lookup(id) ? std::nullopt : std::optional{id};
  }

  constexpr void ApplyInstruction(
    const Hold&,
    animation::Timestamp now,
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) noexcept {
    Reset(ValueAt(now, lookup, cache));
  }

  ActiveTransition transition_{};
  std::optional<SignalId> waiting_for_{};
};

}  // namespace control
