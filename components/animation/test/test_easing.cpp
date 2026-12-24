#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <utility>

#include <unity.h>

#include "animation/easing.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using animation::ResolveEasing;

constexpr float kTolerance{0.00001f};
constexpr int kSamples{256};

struct Family {
  const char* name;
  Easing in;
  Easing out;
  Easing in_out;
  float in_quarter;
  float out_quarter;
  float in_out_quarter;
};

// Reference values at p = 0.25, in protocol order.
constexpr std::array kFamilies{
  Family{
    "Quad",
    Easing::QuadIn,
    Easing::QuadOut,
    Easing::QuadInOut,
    0.0625f,
    0.4375f,
    0.125f
  },
  Family{
    "Cubic",
    Easing::CubicIn,
    Easing::CubicOut,
    Easing::CubicInOut,
    0.015625f,
    0.578125f,
    0.0625f
  },
  Family{
    "Quart",
    Easing::QuartIn,
    Easing::QuartOut,
    Easing::QuartInOut,
    0.00390625f,
    0.68359375f,
    0.03125f
  },
  Family{
    "Quint",
    Easing::QuintIn,
    Easing::QuintOut,
    Easing::QuintInOut,
    0.0009765625f,
    0.7626953125f,
    0.015625f
  },
  Family{
    "Sine",
    Easing::SineIn,
    Easing::SineOut,
    Easing::SineInOut,
    0.07612047f,
    0.38268343f,
    0.14644661f
  },
  Family{
    "Expo",
    Easing::ExpoIn,
    Easing::ExpoOut,
    Easing::ExpoInOut,
    0.00156417f,
    0.82292285f,
    0.01171875f
  },
  Family{
    "Circ",
    Easing::CircIn,
    Easing::CircOut,
    Easing::CircInOut,
    0.03175416f,
    0.66143783f,
    0.06698730f
  },
  Family{
    "Bounce",
    Easing::BounceIn,
    Easing::BounceOut,
    Easing::BounceInOut,
    0.02734375f,
    0.47265625f,
    0.1171875f
  },
  Family{
    "Back",
    Easing::BackIn,
    Easing::BackOut,
    Easing::BackInOut,
    -0.06413656f,
    0.81740969f,
    -0.04384875f
  },
  Family{
    "Elastic",
    Easing::ElasticIn,
    Easing::ElasticOut,
    Easing::ElasticInOut,
    -0.00552427f,
    0.91161165f,
    0.01196944f
  },
};

constexpr std::array kSteps{
  Easing::Steps1,
  Easing::Steps2,
  Easing::Steps4,
  Easing::Steps8,
  Easing::Steps16,
};

static_assert(
  1 + 3 * kFamilies.size() + kSteps.size() == std::to_underlying(Easing::Count)
);

void TestEasingIds() {
  int id{};

  TEST_ASSERT_EQUAL_INT(id, std::to_underlying(Easing::Linear));

  for (const auto& family : kFamilies) {
    for (const auto easing : {family.in, family.out, family.in_out}) {
      ++id;

      TEST_ASSERT_EQUAL_INT_MESSAGE(
        id,
        std::to_underlying(easing),
        family.name
      );
    }
  }

  for (const auto easing : kSteps) {
    ++id;

    TEST_ASSERT_EQUAL_INT(id, std::to_underlying(easing));
  }

  for (int i{}; i < 256; ++i) {
    TEST_ASSERT_TRUE(
      animation::IsValidEasing(static_cast<Easing>(i)) == (i <= id)
    );
  }
}

void TestEndpointsAndRange() {
  for (int id{}; id < std::to_underlying(Easing::Count); ++id) {
    const auto easing{static_cast<Easing>(id)};
    const auto fn{ResolveEasing(easing)};

    char name[24]{};

    std::snprintf(
      name,
      sizeof(name),
      "Easing 0x%02X",
      static_cast<unsigned>(id)
    );

    TEST_ASSERT_TRUE_MESSAGE(fn != nullptr, name);
    TEST_ASSERT_TRUE_MESSAGE(fn(0.0f) == 0.0f, name);
    TEST_ASSERT_TRUE_MESSAGE(fn(1.0f) == 1.0f, name);

    const bool overshoot{
      easing >= Easing::BackIn && easing <= Easing::ElasticInOut
    };

    const bool monotonic{easing < Easing::BounceIn || easing >= Easing::Steps1};

    float previous{};

    for (int i{1}; i <= kSamples; ++i) {
      const float p{static_cast<float>(i) / kSamples};
      const float value{fn(p)};

      TEST_ASSERT_TRUE_MESSAGE(std::isfinite(value), name);

      if (!overshoot) {
        TEST_ASSERT_TRUE_MESSAGE(
          value >= -kTolerance && value <= 1.0f + kTolerance,
          name
        );
      }

      if (monotonic) {
        TEST_ASSERT_TRUE_MESSAGE(value + kTolerance >= previous, name);
      }

      if (easing == Easing::Linear) {
        TEST_ASSERT_TRUE_MESSAGE(value == p, name);
      }

      previous = value;
    }
  }
}

void TestReferenceValues() {
  for (const auto& f : kFamilies) {
    TEST_ASSERT_TRUE_MESSAGE(
      std::abs(ResolveEasing(f.in)(0.25f) - f.in_quarter) <= kTolerance,
      f.name
    );

    TEST_ASSERT_TRUE_MESSAGE(
      std::abs(ResolveEasing(f.out)(0.25f) - f.out_quarter) <= kTolerance,
      f.name
    );

    TEST_ASSERT_TRUE_MESSAGE(
      std::abs(ResolveEasing(f.in_out)(0.25f) - f.in_out_quarter) <= kTolerance,
      f.name
    );
  }
}

void TestSymmetry() {
  for (const auto& f : kFamilies) {
    const auto in{ResolveEasing(f.in)};
    const auto out{ResolveEasing(f.out)};
    const auto in_out{ResolveEasing(f.in_out)};

    for (int i{}; i <= kSamples; ++i) {
      const float p{static_cast<float>(i) / kSamples};

      TEST_ASSERT_TRUE_MESSAGE(
        std::abs(in(p) + out(1.0f - p) - 1.0f) <= kTolerance,
        f.name
      );

      TEST_ASSERT_TRUE_MESSAGE(
        std::abs(in_out(p) + in_out(1.0f - p) - 1.0f) <= kTolerance,
        f.name
      );
    }
  }
}

void TestOvershoot() {
  for (const auto& f : kFamilies) {
    if (f.in != Easing::BackIn && f.in != Easing::ElasticIn) {
      continue;
    }

    const auto in{ResolveEasing(f.in)};
    const auto out{ResolveEasing(f.out)};
    const auto in_out{ResolveEasing(f.in_out)};

    bool below{};
    bool above{};

    for (int i{1}; i < kSamples; ++i) {
      const float p{static_cast<float>(i) / kSamples};
      const float value{in_out(p)};

      below |= value < -kTolerance;
      above |= value > 1.0f + kTolerance;
    }

    TEST_ASSERT_TRUE_MESSAGE(in(0.25f) < 0.0f, f.name);
    TEST_ASSERT_TRUE_MESSAGE(out(0.75f) > 1.0f, f.name);
    TEST_ASSERT_TRUE_MESSAGE(below && above, f.name);
  }
}

void TestBounceTurningPoints() {
  const auto out{ResolveEasing(Easing::BounceOut)};

  constexpr std::array levels{
    1.0f,
    0.75f,
    1.0f,
    0.9375f,
    1.0f,
    0.984375f,
  };

  constexpr std::array times{
    4.0f,
    6.0f,
    8.0f,
    9.0f,
    10.0f,
    10.5f,
  };

  for (std::size_t i{}; i < times.size(); ++i) {
    TEST_ASSERT_TRUE(std::abs(out(times[i] / 11.0f) - levels[i]) <= kTolerance);
  }
}

void TestStepBoundaries() {
  int count{1};

  for (const auto easing : kSteps) {
    const auto fn{ResolveEasing(easing)};

    for (int i{1}; i <= count; ++i) {
      const float boundary{static_cast<float>(i) / (count + 1)};

      TEST_ASSERT_TRUE(
        fn(boundary - kTolerance) == static_cast<float>(i - 1) / count
      );

      TEST_ASSERT_TRUE(
        fn(boundary + kTolerance) == static_cast<float>(i) / count
      );
    }

    count *= 2;
  }
}

}  // namespace

int RunEasingTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEasingIds);
  RUN_TEST(TestEndpointsAndRange);
  RUN_TEST(TestReferenceValues);
  RUN_TEST(TestSymmetry);
  RUN_TEST(TestOvershoot);
  RUN_TEST(TestBounceTurningPoints);
  RUN_TEST(TestStepBoundaries);

  return UNITY_END();
}

}  // namespace tests
