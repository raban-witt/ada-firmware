#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <limits>
#include <optional>

#include "control/live_mapping.hpp"

namespace control {

class SignalStore {
 public:
  [[nodiscard]] constexpr bool Set(SignalId id, SignalValue value) noexcept {
    const bool is_first_value{!valid_[id]};

    values_[id] = value;
    valid_[id] = true;

    return is_first_value;
  }

  [[nodiscard]] constexpr std::optional<SignalValue> operator()(
    SignalId id
  ) const noexcept {
    if (!valid_[id]) {
      return std::nullopt;
    }
    return values_[id];
  }

 private:
  static constexpr std::size_t kCapacity{
    std::numeric_limits<SignalId>::max() + 1
  };

  std::array<SignalValue, kCapacity> values_{};
  std::bitset<kCapacity> valid_{};
};

}  // namespace control
