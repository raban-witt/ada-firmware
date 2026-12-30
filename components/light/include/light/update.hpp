#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <variant>

#include "animation/easing.hpp"
#include "animation/timeline.hpp"
#include "light/detail/parameter_descriptor.hpp"
#include "light/live_mapping.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"

namespace light {

struct Transition {
  animation::Duration duration{};
  std::optional<std::uint16_t> from{};
  std::uint16_t to{};
  animation::Easing easing{animation::Easing::Linear};

  constexpr bool operator==(const Transition&) const = default;
};

struct Hold {
  constexpr bool operator==(const Hold&) const = default;
};

struct LiveTransition {
  LiveMapping mapping{};
  animation::Duration duration{};
  animation::Easing easing{animation::Easing::Linear};

  constexpr bool operator==(const LiveTransition&) const = default;
};

using Instruction = std::variant<Transition, Hold, LiveTransition>;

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
    Assign(mask, light::Hold{});
  }

  constexpr void Live(
    Parameter mask,
    const LiveMapping& mapping,
    animation::Duration duration = 0,
    animation::Easing easing = animation::Easing::Linear
  ) noexcept {
    Assign(
      mask,
      LiveTransition{.mapping = mapping, .duration = duration, .easing = easing}
    );
  }

  constexpr void Assign(Parameter mask, Instruction instruction) noexcept {
    std::visit([](auto& value) { Normalize(value); }, instruction);

    AssignEach(mask, [&instruction](auto) noexcept -> const Instruction& {
      return instruction;
    });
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
      Transition transition{
        .duration = duration,
        .from = from ? std::optional{from->*member} : std::nullopt,
        .to = to.*member,
        .easing = easing
      };

      Normalize(transition);
      return transition;
    });
  }

  static constexpr void Normalize(Transition& value) noexcept {
    assert(animation::IsValidEasing(value.easing));

    if (value.duration == 0) {
      value.from.reset();
      value.easing = animation::Easing::Linear;
    }
  }

  static constexpr void Normalize(LiveTransition& value) noexcept {
    assert(value.mapping.IsValid());
    assert(animation::IsValidEasing(value.easing));

    if (value.duration == 0) {
      value.easing = animation::Easing::Linear;
    }
  }

  static constexpr void Normalize(light::Hold&) noexcept {}

  Parameter mask_{Parameter::None};
  std::array<Instruction, detail::kParameters.size()> instructions_{};
};

}  // namespace light
