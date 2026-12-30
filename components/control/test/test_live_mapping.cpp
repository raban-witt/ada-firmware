#include <initializer_list>
#include <type_traits>
#include <utility>

#include <unity.h>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "control/live_mapping.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using control::LiveMapping;
using control::kMaxSignalValue;

static_assert(std::is_trivially_copyable_v<LiveMapping>);

constexpr LiveMapping kMapping{
  .signal_id = 7, .input_min = 100, .input_max = 500, .from = 2000, .to = 10000
};

static_assert(kMapping.IsValid());
static_assert(kMapping.ValueAt(300) == 6000);

void TestMappingValidation() {
  auto mapping{kMapping};
  mapping.signal_id = 255;
  TEST_ASSERT_TRUE(mapping.IsValid());
  TEST_ASSERT_FALSE(mapping == kMapping);

  mapping.input_max = mapping.input_min;
  TEST_ASSERT_FALSE(mapping.IsValid());
  mapping.input_max = 99;
  TEST_ASSERT_FALSE(mapping.IsValid());

  mapping = kMapping;
  mapping.easing = Easing::Count;
  TEST_ASSERT_FALSE(mapping.IsValid());
}

void TestMappingFullRange() {
  const LiveMapping mapping{.to = kMaxSignalValue};
  TEST_ASSERT_TRUE(mapping.IsValid());
  TEST_ASSERT_EQUAL_UINT16(0, mapping.ValueAt(0));
  TEST_ASSERT_EQUAL_UINT16(32768, mapping.ValueAt(32768));
  TEST_ASSERT_EQUAL_UINT16(65535, mapping.ValueAt(kMaxSignalValue));
}

void TestMappingClampsInput() {
  TEST_ASSERT_EQUAL_UINT16(2000, kMapping.ValueAt(0));
  TEST_ASSERT_EQUAL_UINT16(2000, kMapping.ValueAt(100));
  TEST_ASSERT_EQUAL_UINT16(4000, kMapping.ValueAt(200));
  TEST_ASSERT_EQUAL_UINT16(10000, kMapping.ValueAt(500));
  TEST_ASSERT_EQUAL_UINT16(10000, kMapping.ValueAt(kMaxSignalValue));
}

void TestMappingSingleStepInputRange() {
  const LiveMapping mapping{
    .input_min = 65534, .input_max = 65535, .from = 10, .to = 20
  };
  TEST_ASSERT_TRUE(mapping.IsValid());
  TEST_ASSERT_EQUAL_UINT16(10, mapping.ValueAt(65533));
  TEST_ASSERT_EQUAL_UINT16(10, mapping.ValueAt(65534));
  TEST_ASSERT_EQUAL_UINT16(20, mapping.ValueAt(65535));
}

void TestMappingDescendingTemperature() {
  const LiveMapping mapping{.input_max = 100, .from = 6500, .to = 3000};
  TEST_ASSERT_TRUE(mapping.IsValid());
  TEST_ASSERT_EQUAL_UINT16(6500, mapping.ValueAt(0));
  TEST_ASSERT_EQUAL_UINT16(5625, mapping.ValueAt(25));
  TEST_ASSERT_EQUAL_UINT16(3000, mapping.ValueAt(100));
}

void TestMappingConstantOutput() {
  const LiveMapping mapping{.from = 42, .to = 42, .easing = Easing::BackOut};
  TEST_ASSERT_TRUE(mapping.IsValid());
  TEST_ASSERT_EQUAL_UINT16(42, mapping.ValueAt(0));
  TEST_ASSERT_EQUAL_UINT16(42, mapping.ValueAt(49152));
  TEST_ASSERT_EQUAL_UINT16(42, mapping.ValueAt(kMaxSignalValue));
}

void TestMappingAppliesEasingAfterNormalization() {
  auto mapping{kMapping};
  mapping.easing = Easing::QuadIn;
  TEST_ASSERT_EQUAL_UINT16(4000, mapping.ValueAt(300));
  mapping.easing = Easing::QuadOut;
  TEST_ASSERT_EQUAL_UINT16(8000, mapping.ValueAt(300));
  mapping.easing = Easing::SineInOut;
  TEST_ASSERT_EQUAL_UINT16(6000, mapping.ValueAt(300));
  mapping.easing = Easing::Steps4;
  TEST_ASSERT_EQUAL_UINT16(4000, mapping.ValueAt(220));
}

void TestMappingPreservesOvershootWithHeadroom() {
  auto mapping{kMapping};
  for (const auto easing : {Easing::BackIn, Easing::ElasticIn}) {
    mapping.easing = easing;
    TEST_ASSERT_TRUE(mapping.ValueAt(200) < mapping.from);
  }
  for (const auto easing : {Easing::BackOut, Easing::ElasticOut}) {
    mapping.easing = easing;
    TEST_ASSERT_TRUE(mapping.ValueAt(400) > mapping.to);
  }
}

void TestMappingSaturatesAtTechnicalLimits() {
  LiveMapping mapping{.input_max = 100, .to = 65535, .easing = Easing::BackIn};
  TEST_ASSERT_EQUAL_UINT16(0, mapping.ValueAt(25));
  mapping.easing = Easing::BackOut;
  TEST_ASSERT_EQUAL_UINT16(65535, mapping.ValueAt(75));
}

void TestMappingSharedCacheUsesCurrentOutputRange() {
  animation::EasingCache cache{};
  auto other{kMapping};
  other.from = 6000;
  other.to = 2000;
  TEST_ASSERT_EQUAL_UINT16(4000, kMapping.ValueAt(200, cache));
  TEST_ASSERT_EQUAL_UINT16(5000, other.ValueAt(200, cache));
  other.input_max = 300;
  TEST_ASSERT_EQUAL_UINT16(4000, other.ValueAt(200, cache));
  other.easing = Easing::QuadIn;
  TEST_ASSERT_EQUAL_UINT16(5000, other.ValueAt(200, cache));
}

void TestMappingEndpointsForAllEasings() {
  auto mapping{kMapping};
  animation::EasingCache cache{};
  for (int id{}; id < std::to_underlying(Easing::Count); ++id) {
    mapping.easing = static_cast<Easing>(id);
    TEST_ASSERT_TRUE(mapping.IsValid());
    TEST_ASSERT_EQUAL_UINT16(mapping.from, mapping.ValueAt(0, cache));
    TEST_ASSERT_EQUAL_UINT16(mapping.to, mapping.ValueAt(kMaxSignalValue, cache));
  }
}

}  // namespace

int RunLiveMappingTests() {
  UNITY_BEGIN();

  RUN_TEST(TestMappingValidation);
  RUN_TEST(TestMappingFullRange);
  RUN_TEST(TestMappingClampsInput);
  RUN_TEST(TestMappingSingleStepInputRange);
  RUN_TEST(TestMappingDescendingTemperature);
  RUN_TEST(TestMappingConstantOutput);
  RUN_TEST(TestMappingAppliesEasingAfterNormalization);
  RUN_TEST(TestMappingPreservesOvershootWithHeadroom);
  RUN_TEST(TestMappingSaturatesAtTechnicalLimits);
  RUN_TEST(TestMappingSharedCacheUsesCurrentOutputRange);
  RUN_TEST(TestMappingEndpointsForAllEasings);

  return UNITY_END();
}

}  // namespace tests
