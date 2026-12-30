#pragma once

#include <cassert>
#include <cstdint>

#include "animation/easing.hpp"

namespace animation {

// Reuse the last evaluation for identical progress inputs and easing.
// The factor may overshoot [0, 1] depending on the easing function.
class EasingCache {
 public:
  [[nodiscard]] constexpr float Evaluate(
    std::uint32_t numerator,
    std::uint32_t denominator,
    EasingFunction easing
  ) noexcept {
    assert(denominator > 0);
    assert(numerator <= denominator);
    assert(easing != nullptr);

    if (numerator == numerator_ && denominator == denominator_ &&
        easing == easing_) {
      return factor_;
    }

    numerator_ = numerator;
    denominator_ = denominator;
    easing_ = easing;
    factor_ = easing_(static_cast<float>(numerator_) / denominator_);

    return factor_;
  }

 private:
  std::uint32_t numerator_{};
  std::uint32_t denominator_{};
  EasingFunction easing_{};
  float factor_{};
};

}  // namespace animation
