#include "light/signal_store.hpp"

#include <cstddef>
#include <limits>

#include <unity.h>

#include "animation/easing_cache.hpp"
#include "light/live_mapping.hpp"
#include "light/value_source.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using light::SignalId;
using light::SignalStore;
using light::SignalValue;

constexpr auto kLastId{std::numeric_limits<SignalId>::max()};

static_assert(light::SignalLookup<SignalStore>);
static_assert([] {
  SignalStore signals{};
  signals.Set(kLastId, 0);
  return signals(kLastId) == 0 && !signals(0).has_value();
}());

void TestSignalsInitiallyMissing() {
  const SignalStore signals{};
  for (std::size_t i{}; i <= kLastId; ++i) {
    TEST_ASSERT_FALSE(signals(static_cast<SignalId>(i)).has_value());
  }
}

void TestLatestSignalValueIncludesZero() {
  SignalStore signals{};
  signals.Set(7, 0);
  TEST_ASSERT_TRUE(signals(7) == 0);
  signals.Set(7, light::kMaxSignalValue);
  TEST_ASSERT_TRUE(signals(7) == light::kMaxSignalValue);
  signals.Set(7, 0);
  TEST_ASSERT_TRUE(signals(7) == 0);
}

void TestSignalIdsAreIndependent() {
  SignalStore signals{};
  for (std::size_t i{}; i <= kLastId; ++i) {
    const auto id{static_cast<SignalId>(i)};
    TEST_ASSERT_FALSE(signals(id).has_value());
    signals.Set(id, static_cast<SignalValue>(i + 1));
  }

  for (std::size_t i{}; i <= kLastId; ++i) {
    TEST_ASSERT_TRUE(signals(static_cast<SignalId>(i)) == i + 1);
  }
}

void TestSignalStoresAreIndependent() {
  SignalStore first{};
  SignalStore second{};
  first.Set(kLastId, 123);
  TEST_ASSERT_FALSE(second(kLastId).has_value());
  second.Set(kLastId, 456);
  TEST_ASSERT_TRUE(first(kLastId) == 123);
  TEST_ASSERT_TRUE(second(kLastId) == 456);
}

void TestValueSourceReadsCurrentSignal() {
  SignalStore signals{};
  animation::EasingCache cache{};
  const light::ValueSource source{light::LiveMapping{
    .signal_id = 7, .input_max = 100, .from = 2000, .to = 10000
  }};

  signals.Set(6, 100);
  TEST_ASSERT_FALSE(source.ValueAt(signals, cache).has_value());
  signals.Set(7, 0);
  TEST_ASSERT_TRUE(source.ValueAt(signals, cache) == 2000);
  signals.Set(7, 50);
  TEST_ASSERT_TRUE(source.ValueAt(signals, cache) == 6000);
}

}  // namespace

int RunSignalStoreTests() {
  UNITY_BEGIN();

  RUN_TEST(TestSignalsInitiallyMissing);
  RUN_TEST(TestLatestSignalValueIncludesZero);
  RUN_TEST(TestSignalIdsAreIndependent);
  RUN_TEST(TestSignalStoresAreIndependent);
  RUN_TEST(TestValueSourceReadsCurrentSignal);

  return UNITY_END();
}

}  // namespace tests
