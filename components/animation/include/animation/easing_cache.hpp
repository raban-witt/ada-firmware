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
    Easing easing
  ) noexcept {
    assert(denominator > 0);
    assert(numerator <= denominator);
    assert(IsValidEasing(easing));

    if (numerator == numerator_ && denominator == denominator_ &&
        easing == easing_) {
      return factor_;
    }

    numerator_ = numerator;
    denominator_ = denominator;
    easing_ = easing;

    const auto progress{static_cast<float>(numerator) / denominator};
    factor_ =
      easing == Easing::Linear ? progress : ResolveEasing(easing)(progress);

    return factor_;
  }

 private:
  std::uint32_t numerator_{};
  std::uint32_t denominator_{};
  Easing easing_{};
  float factor_{};
};

}  // namespace animation
