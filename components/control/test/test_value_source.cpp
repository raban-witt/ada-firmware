#include <optional>

#include <unity.h>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "control/live_mapping.hpp"
#include "control/value_source.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::EasingCache;
using control::LiveMapping;
using control::SignalId;
using control::SignalValue;
using control::ValueSource;

constexpr LiveMapping kMapping{
  .signal_id = 7,
  .input_min = 100,
  .input_max = 500,
  .from = 2000,
  .to = 10000,
  .easing = animation::Easing::QuadIn
};

void TestStaticSourcesSkipLookup() {
  EasingCache cache{};
  int calls{};
  const auto lookup{[&](SignalId) noexcept -> std::optional<SignalValue> {
    ++calls;
    return std::nullopt;
  }};

  TEST_ASSERT_TRUE(ValueSource{}.ValueAt(lookup, cache) == 0);
  TEST_ASSERT_TRUE(ValueSource{65535}.ValueAt(lookup, cache) == 65535);
  TEST_ASSERT_EQUAL_INT(0, calls);
}

void TestLiveSourceRequestsMappedSignal() {
  EasingCache cache{};
  const ValueSource source{kMapping};
  const auto lookup{[](SignalId id) noexcept -> std::optional<SignalValue> {
    if (id == 7) {
      return 300;
    }
    return std::nullopt;
  }};

  TEST_ASSERT_TRUE(source.ValueAt(lookup, cache) == 4000);
}

void TestMissingSignalDiffersFromZero() {
  EasingCache cache{};
  const ValueSource source{kMapping};
  std::optional<SignalValue> signal;
  const auto lookup{[&](SignalId) noexcept { return signal; }};

  TEST_ASSERT_FALSE(source.ValueAt(lookup, cache).has_value());
  signal = 0;
  TEST_ASSERT_TRUE(source.ValueAt(lookup, cache) == 2000);
  signal = 500;
  TEST_ASSERT_TRUE(source.ValueAt(lookup, cache) == 10000);
  signal.reset();
  TEST_ASSERT_FALSE(source.ValueAt(lookup, cache).has_value());
}

void TestSourceEqualityAndMappingOwnership() {
  auto mapping{kMapping};
  const ValueSource source{mapping};
  mapping.signal_id = 8;

  TEST_ASSERT_TRUE(source == ValueSource{kMapping});
  TEST_ASSERT_FALSE(source == ValueSource{mapping});
  TEST_ASSERT_FALSE(source == ValueSource{2000});
  TEST_ASSERT_TRUE(ValueSource{} == ValueSource{0});
  TEST_ASSERT_FALSE(ValueSource{1} == ValueSource{0});
}

}  // namespace

int RunValueSourceTests() {
  UNITY_BEGIN();

  RUN_TEST(TestStaticSourcesSkipLookup);
  RUN_TEST(TestLiveSourceRequestsMappedSignal);
  RUN_TEST(TestMissingSignalDiffersFromZero);
  RUN_TEST(TestSourceEqualityAndMappingOwnership);

  return UNITY_END();
}

}  // namespace tests
