#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <variant>

#include "animation/easing.hpp"
#include "animation/timeline.hpp"
#include "control/instruction.hpp"
#include "control/live_mapping.hpp"
#include "light/detail/parameter_descriptor.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"

namespace light {

// Each write replaces the instruction for every selected parameter.
// Parameters outside the mask retain their previous instructions.
class Update {
 public:
  constexpr void Set(Parameter mask, const State& state) noexcept {
    AssignState(mask, nullptr, state, 0, animation::Easing::Linear);
  }

  constexpr void To(
    Parameter mask,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    AssignState(mask, nullptr, to, duration, easing);
  }

  constexpr void FromTo(
    Parameter mask,
    const State& from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    AssignState(mask, &from, to, duration, easing);
  }

  constexpr void Hold(Parameter mask) noexcept {
    Assign(mask, control::Hold{});
  }

  constexpr void Live(
    Parameter mask,
    const control::LiveMapping& mapping,
    animation::Duration duration = 0,
    animation::Easing easing = animation::Easing::Linear
  ) noexcept {
    Assign(
      mask,
      control::LiveTransition{
        .mapping = mapping,
        .duration = duration,
        .easing = easing
      }
    );
  }

  constexpr void Assign(
    Parameter mask,
    control::Instruction instruction
  ) noexcept {
    std::visit([](auto& value) { Normalize(value); }, instruction);

    AssignEach(mask, [&instruction](auto) noexcept -> const control::Instruction& {
      return instruction;
    });
  }

  [[nodiscard]] constexpr const control::Instruction& instruction(
    Parameter parameter
  ) const noexcept {
    return instructions_[IndexOf(parameter)];
  }

  [[nodiscard]] constexpr Parameter mask() const noexcept {
    return mask_;
  }

  constexpr bool operator==(const Update&) const = default;

 private:
  constexpr void
  AssignEach(Parameter mask, const auto& make_instruction) noexcept {
    assert(IsValidMask(mask));

    for (const auto& [parameter, member] : detail::kParameters) {
      if (Contains(mask, parameter)) {
        instructions_[IndexOf(parameter)] = make_instruction(member);
      }
    }

    mask_ = mask_ | mask;
  }

  constexpr void AssignState(
    Parameter mask,
    const State* from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    AssignEach(mask, [&](auto member) noexcept {
      control::Transition transition{
        .duration = duration,
        .from = from ? std::optional{from->*member} : std::nullopt,
        .to = to.*member,
        .easing = easing
      };

      Normalize(transition);
      return transition;
    });
  }

  static constexpr void Normalize(control::Transition& value) noexcept {
    assert(animation::IsValidEasing(value.easing));

    if (value.duration == 0) {
      value.from.reset();
      value.easing = animation::Easing::Linear;
    }
  }

  static constexpr void Normalize(control::LiveTransition& value) noexcept {
    assert(value.mapping.IsValid());
    assert(animation::IsValidEasing(value.easing));

    if (value.duration == 0) {
      value.easing = animation::Easing::Linear;
    }
  }

  static constexpr void Normalize(control::Hold&) noexcept {}

  Parameter mask_{Parameter::None};
  std::array<control::Instruction, detail::kParameters.size()> instructions_{};
};

}  // namespace light
