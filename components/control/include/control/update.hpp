#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <utility>
#include <variant>

#include "animation/easing.hpp"
#include "control/bitmask.hpp"
#include "control/instruction.hpp"
#include "control/operation.hpp"
#include "control/profile.hpp"
#include "control/timeline.hpp"

namespace control {

// Each assignment replaces the instruction for every selected parameter.
// A rejected assignment leaves the entire update unchanged.
// Parameters outside the mask retain their previous instructions.
template <Profile P>
class Update {
  using Parameter = typename P::Parameter;

 public:
  constexpr void Reset() noexcept {
    mask_ = Parameter::None;
  }

  [[nodiscard]] constexpr bool
  Assign(Parameter mask, Instruction instruction) noexcept {
    const auto operations =
      std::visit([](auto& value) { return Normalize(value); }, instruction);

    if (!Supports(mask, operations)) {
      return false;
    }

    for (std::size_t i{}; i < P::kParameters.size(); ++i) {
      if (Contains(mask, P::kParameters[i].parameter)) {
        instructions_[i] = instruction;
      }
    }

    mask_ = mask_ | mask;
    return true;
  }

  [[nodiscard]] constexpr const Instruction& instruction(
    Parameter parameter
  ) const noexcept {
    assert(Contains(mask_, parameter));
    return instructions_[IndexOf(parameter)];
  }

  [[nodiscard]] constexpr Parameter mask() const noexcept {
    return mask_;
  }

  [[nodiscard]] constexpr bool operator==(const Update& other) const noexcept {
    if (mask_ != other.mask_) {
      return false;
    }

    for (std::size_t i{}; i < P::kParameters.size(); ++i) {
      if (Contains(mask_, P::kParameters[i].parameter) &&
          instructions_[i] != other.instructions_[i]) {
        return false;
      }
    }

    return true;
  }

 private:
  // Index by operation mask, including combinations of operations.
  static constexpr auto kSupportedParameters = []() consteval {
    constexpr std::size_t count = std::to_underlying(Operation::All) + 1;
    std::array<Parameter, count> masks{};

    for (std::size_t i{1}; i < masks.size(); ++i) {
      const auto operations = static_cast<Operation>(i);

      for (const auto& descriptor : P::kParameters) {
        if (descriptor.Supports(operations)) {
          masks[i] = masks[i] | descriptor.parameter;
        }
      }
    }

    return masks;
  }();

  [[nodiscard]] static constexpr bool
  Supports(Parameter mask, Operation operations) noexcept {
    return mask != Parameter::None && IsValidMask(operations) &&
           Contains(kSupportedParameters[std::to_underlying(operations)], mask);
  }

  static constexpr Operation Normalize(Timeline& timeline) noexcept {
    if (!timeline.IsValid()) {
      return Operation::None;
    }

    for (std::size_t i{}; i < timeline.count; ++i) {
      auto& action = timeline.actions[i];

      if (action.duration == 0) {
        action.from.reset();
        action.easing = animation::Easing::Linear;
      }
    }

    return timeline.RequiredOperations();
  }

  static constexpr Operation Normalize(LiveTransition& transition) noexcept {
    if (!transition.IsValid()) {
      return Operation::None;
    }

    if (transition.duration == 0) {
      transition.easing = animation::Easing::Linear;
    }

    return Operation::Live;
  }

  static constexpr Operation Normalize(Hold&) noexcept {
    return Operation::Hold;
  }

  Parameter mask_{Parameter::None};
  std::array<Instruction, P::kParameters.size()> instructions_{};
};

}  // namespace control
