#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <variant>

#include "animation/fade.hpp"
#include "light/detail/parameter_descriptor.hpp"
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

using Instruction = std::variant<Transition, Hold>;

class Update {
 public:
  constexpr void Set(Parameter mask, const State& state) noexcept {
    Assign(mask, nullptr, state, 0, animation::Easing::Linear);
  }

  constexpr void To(
    Parameter mask,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    Assign(mask, nullptr, to, duration, easing);
  }

  constexpr void FromTo(
    Parameter mask,
    const State& from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    Assign(mask, &from, to, duration, easing);
  }

  constexpr void Hold(Parameter mask) noexcept {
    assert(IsValidMask(mask));

    for (const auto& [parameter, _] : detail::kParameters) {
      if (Contains(mask, parameter)) {
        instructions_[IndexOf(parameter)] = light::Hold{};
      }
    }

    mask_ = mask_ | mask;
  }

  constexpr void Assign(Parameter parameter, const Transition& value) noexcept {
    assert(animation::IsValidEasing(value.easing));

    // A zero-duration fade has the same representation as Set.
    instructions_[IndexOf(parameter)] =
      value.duration == 0 ? Transition{.to = value.to} : value;
    mask_ = mask_ | parameter;
  }

  [[nodiscard]] constexpr const Instruction& instruction(
    Parameter parameter
  ) const noexcept {
    return instructions_[IndexOf(parameter)];
  }

  constexpr bool operator==(const Update&) const = default;

  [[nodiscard]] constexpr Parameter mask() const noexcept {
    return mask_;
  }

 private:
  constexpr void Assign(
    Parameter mask,
    const State* from,
    const State& to,
    animation::Duration duration,
    animation::Easing easing
  ) noexcept {
    assert(IsValidMask(mask));

    for (const auto& [parameter, member] : detail::kParameters) {
      if (!Contains(mask, parameter)) {
        continue;
      }

      Assign(
        parameter,
        {
          .duration = duration,
          .from = from ? std::optional{from->*member} : std::nullopt,
          .to = to.*member,
          .easing = easing,
        }
      );
    }
  }

  Parameter mask_{Parameter::None};
  std::array<Instruction, detail::kParameters.size()> instructions_{};
};

}  // namespace light
