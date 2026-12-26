#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <ranges>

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
};

// Each write replaces the entire transition for the selected parameters.
// An empty update leaves every running fade untouched.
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

  [[nodiscard]] constexpr Parameter Mask() const noexcept {
    return mask_;
  }

  [[nodiscard]] constexpr const auto& Transitions() const noexcept {
    return transitions_;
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
    assert(animation::IsValidEasing(easing));

    mask_ = mask_ | mask;
    for (auto&& [transition, descriptor] :
         std::views::zip(transitions_, detail::kParameters)) {
      const auto& [parameter, member]{descriptor};
      if (!Contains(mask, parameter)) {
        continue;
      }

      transition = Transition{
        .duration = duration,
        .from = from ? std::optional{from->*member} : std::nullopt,
        .to = to.*member,
        .easing = easing,
      };
    }
  }

  Parameter mask_{Parameter::None};
  std::array<Transition, detail::kParameters.size()> transitions_{};
};

}  // namespace light
