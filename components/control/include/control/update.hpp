#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <utility>
#include <variant>

#include "animation/easing.hpp"
#include "animation/timeline.hpp"
#include "control/bitmask.hpp"
#include "control/instruction.hpp"
#include "control/live_mapping.hpp"
#include "control/operation.hpp"
#include "control/profile.hpp"

namespace control {

// Each write replaces the instruction for every selected parameter.
// A rejected write returns false and leaves the entire update unchanged.
// Parameters outside the mask retain their previous instructions.
template <Profile P>
class Update {
  using Parameter = typename P::Parameter;
  using State = typename P::State;

 public:
  constexpr bool Set(Parameter mask, const State& state) noexcept {
    return AssignState(mask, nullptr, state, 0, animation::Easing::Linear);
  }

  constexpr bool To(
    Parameter mask,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    return AssignState(mask, nullptr, to, duration, easing);
  }

  constexpr bool FromTo(
    Parameter mask,
    const State& from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    return AssignState(mask, &from, to, duration, easing);
  }

  constexpr bool Hold(Parameter mask) noexcept {
    return Assign(mask, control::Hold{});
  }

  constexpr bool Live(
    Parameter mask,
    const LiveMapping& mapping,
    animation::Duration duration = 0,
    animation::Easing easing = animation::Easing::Linear
  ) noexcept {
    return Assign(
      mask,
      LiveTransition{.mapping = mapping, .duration = duration, .easing = easing}
    );
  }

  constexpr bool Assign(Parameter mask, Instruction instruction) noexcept {
    const auto operation = std::visit(
      [](auto& value) { return Normalize(value); }, instruction
    );
    return AssignEach(
      mask, operation, [&instruction](auto) -> const Instruction& {
        return instruction;
      }
    );
  }

  [[nodiscard]] constexpr const Instruction& instruction(
    Parameter parameter
  ) const noexcept {
    return instructions_[IndexOf(parameter)];
  }

  [[nodiscard]] constexpr Parameter mask() const noexcept {
    return mask_;
  }

  constexpr bool operator==(const Update&) const = default;

 private:
  // Index by operation bit, independent of descriptor order.
  static constexpr auto kSupportedParameters = []() consteval {
    constexpr auto count = std::bit_width(std::to_underlying(Operation::All));
    std::array<Parameter, count> masks{};

    for (std::size_t i{}; i < masks.size(); ++i) {
      const auto operation = static_cast<Operation>(1u << i);
      for (const auto& descriptor : P::kParameters) {
        if (descriptor.Supports(operation)) {
          masks[i] = masks[i] | descriptor.parameter;
        }
      }
    }

    return masks;
  }();

  constexpr bool AssignEach(
    Parameter mask,
    Operation operation,
    const auto& make_instruction
  ) noexcept {
    if (mask == Parameter::None || operation == Operation::None) {
      return false;
    }

    // Normalize returns one operation bit or None. Unknown parameter bits
    // are absent from every supported mask and reject the entire write.
    if (!Contains(kSupportedParameters[IndexOf(operation)], mask)) {
      return false;
    }

    for (const auto& descriptor : P::kParameters) {
      if (Contains(mask, descriptor.parameter)) {
        instructions_[IndexOf(descriptor.parameter)] =
          make_instruction(descriptor.member);
      }
    }

    mask_ = mask_ | mask;
    return true;
  }

  constexpr bool AssignState(
    Parameter mask,
    const State* from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    Transition base{.duration = duration, .easing = easing};
    const auto operation = Normalize(base);
    return AssignEach(mask, operation, [&](auto member) noexcept {
      auto transition = base;
      if (from && operation == Operation::Fade) {
        transition.from = from->*member;
      }
      transition.to = to.*member;
      return transition;
    });
  }

  // Classify the effective instruction, including direct calls to Assign.
  static constexpr Operation Normalize(Transition& value) noexcept {
    if (!animation::IsValidEasing(value.easing)) {
      return Operation::None;
    }
    if (value.duration != 0) {
      return Operation::Fade;
    }
    value.from.reset();
    value.easing = animation::Easing::Linear;
    return Operation::Set;
  }

  static constexpr Operation Normalize(LiveTransition& value) noexcept {
    if (!value.mapping.IsValid() ||
        !animation::IsValidEasing(value.mapping.easing) ||
        !animation::IsValidEasing(value.easing)) {
      return Operation::None;
    }
    if (value.duration == 0) {
      value.easing = animation::Easing::Linear;
    }
    return Operation::Live;
  }

  static constexpr Operation Normalize(control::Hold&) noexcept {
    return Operation::Hold;
  }

  Parameter mask_{Parameter::None};
  std::array<Instruction, P::kParameters.size()> instructions_{};
};

}  // namespace control
