#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

namespace animation::detail {

[[nodiscard]] constexpr float Linear(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return p;
}

template <int Exponent>
  requires(Exponent >= 2 && Exponent <= 5)
[[nodiscard]] constexpr float PowerIn(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  if constexpr (Exponent == 2) {
    return p * p;
  } else if constexpr (Exponent == 3) {
    return p * p * p;
  } else if constexpr (Exponent == 4) {
    const float p2{p * p};
    return p2 * p2;
  } else {
    const float p2{p * p};
    return p2 * p2 * p;
  }
}

template <int Exponent>
  requires(Exponent >= 2 && Exponent <= 5)
[[nodiscard]] constexpr float PowerOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return 1.0f - PowerIn<Exponent>(1.0f - p);
}

template <int Exponent>
  requires(Exponent >= 2 && Exponent <= 5)
[[nodiscard]] constexpr float PowerInOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return p < 0.5f ? PowerIn<Exponent>(p * 2.0f) * 0.5f
                  : 1.0f - PowerIn<Exponent>((1.0f - p) * 2.0f) * 0.5f;
}

[[nodiscard]] constexpr float SineIn(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  if (p == 0.0f || p == 1.0f) {
    return p;
  }

  return 1.0f - std::cos(p * std::numbers::pi_v<float> / 2.0f);
}

[[nodiscard]] constexpr float SineOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  if (p == 0.0f || p == 1.0f) {
    return p;
  }

  return std::sin(p * std::numbers::pi_v<float> / 2.0f);
}

[[nodiscard]] constexpr float SineInOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  if (p == 0.0f || p == 1.0f) {
    return p;
  }

  return 0.5f * (1.0f - std::cos(std::numbers::pi_v<float> * p));
}

[[nodiscard]] constexpr float ExpoIn(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  const float p2{p * p};
  const float p6{p2 * p2 * p2};

  return std::exp2(10.0f * (p - 1.0f)) * p + p6 * (1.0f - p);
}

[[nodiscard]] constexpr float ExpoOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return 1.0f - ExpoIn(1.0f - p);
}

[[nodiscard]] constexpr float ExpoInOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return p < 0.5f ? ExpoIn(p * 2.0f) * 0.5f
                  : 1.0f - ExpoIn((1.0f - p) * 2.0f) * 0.5f;
}

[[nodiscard]] constexpr float CircIn(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return 1.0f - std::sqrt(1.0f - p * p);
}

[[nodiscard]] constexpr float CircOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return 1.0f - CircIn(1.0f - p);
}

[[nodiscard]] constexpr float CircInOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return p < 0.5f ? CircIn(p * 2.0f) * 0.5f
                  : 1.0f - CircIn((1.0f - p) * 2.0f) * 0.5f;
}

[[nodiscard]] constexpr float BounceOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  constexpr float n{7.5625f};
  constexpr float c{2.75f};

  constexpr float n1{1.0f / c};
  constexpr float n2{2.0f / c};
  constexpr float n3{2.5f / c};

  constexpr float b1{1.5f / c};
  constexpr float b2{2.25f / c};
  constexpr float b3{2.625f / c};

  if (p < n1) {
    return n * p * p;
  }

  if (p < n2) {
    p -= b1;
    return n * p * p + 0.75f;
  }

  if (p < n3) {
    p -= b2;
    return n * p * p + 0.9375f;
  }

  p -= b3;
  return n * p * p + 0.984375f;
}

[[nodiscard]] constexpr float BounceIn(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return 1.0f - BounceOut(1.0f - p);
}

[[nodiscard]] constexpr float BounceInOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return p < 0.5f ? BounceIn(p * 2.0f) * 0.5f
                  : BounceOut(p * 2.0f - 1.0f) * 0.5f + 0.5f;
}

template <float Overshoot = 1.70158f>
[[nodiscard]] constexpr float BackOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  if (p == 0.0f) {
    return 0.0f;
  }

  const float f{p - 1.0f};

  return f * f * ((Overshoot + 1.0f) * f + Overshoot) + 1.0f;
}

template <float Overshoot = 1.70158f>
[[nodiscard]] constexpr float BackIn(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return 1.0f - BackOut<Overshoot>(1.0f - p);
}

template <float Overshoot = 1.70158f>
[[nodiscard]] constexpr float BackInOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return p < 0.5f ? BackIn<Overshoot>(p * 2.0f) * 0.5f
                  : BackOut<Overshoot>(p * 2.0f - 1.0f) * 0.5f + 0.5f;
}

template <int Count = 1, bool ImmediateStart = false>
  requires(Count > 0)
[[nodiscard]] constexpr float Steps(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  if (p == 1.0f) {
    return 1.0f;
  }

  constexpr float inverse_steps{1.0f / Count};
  constexpr float multiplier{static_cast<float>(Count) +
                             (ImmediateStart ? 0.0f : 1.0f)};
  constexpr int offset{ImmediateStart ? 1 : 0};

  const auto step{static_cast<int>(multiplier * p)};

  return std::min(step + offset, Count) * inverse_steps;
}

template <float Amplitude = 1.0f, float Period = 0.3f>
  requires(Amplitude > 0.0f && Period > 0.0f)
[[nodiscard]] constexpr float ElasticOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  if (p == 0.0f || p == 1.0f) {
    return p;
  }

  constexpr float amplitude{std::max(Amplitude, 1.0f)};
  constexpr float period{Period / std::min(Amplitude, 1.0f)};
  constexpr float omega{2.0f * std::numbers::pi_v<float> / period};

  const float phase{amplitude == 1.0f ? std::numbers::pi_v<float> / 2.0f
                                      : std::asin(1.0f / amplitude)};

  return amplitude * std::exp2(-10.0f * p) * std::sin(p * omega - phase) + 1.0f;
}

template <float Amplitude = 1.0f, float Period = 0.3f>
  requires(Amplitude > 0.0f && Period > 0.0f)
[[nodiscard]] constexpr float ElasticIn(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return 1.0f - ElasticOut<Amplitude, Period>(1.0f - p);
}

template <float Amplitude = 1.0f, float Period = 0.45f>
  requires(Amplitude > 0.0f && Period > 0.0f)
[[nodiscard]] constexpr float ElasticInOut(float p) noexcept {
  assert(p >= 0.0f && p <= 1.0f);

  return p < 0.5f
             ? ElasticIn<Amplitude, Period>(p * 2.0f) * 0.5f
             : ElasticOut<Amplitude, Period>(p * 2.0f - 1.0f) * 0.5f + 0.5f;
}

} // namespace animation::detail
