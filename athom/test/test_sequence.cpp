#include <array>
#include <cstddef>

#include <unity.h>

#include "athom/sequence.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using athom::Duties;

constexpr Duties kRed{8191, 0, 0, 0, 0};
constexpr Duties kWarm{0, 0, 0, 7781, 0};
constexpr Duties kCold{0, 0, 0, 0, 7781};

struct Trace {
  athom::Sequence sequence{};
  std::array<Duties, 8> frames{};
  std::array<unsigned, 8> waits_before{};
  std::size_t count{};
  unsigned waits{};
  unsigned failures{};

  int Send(const Duties& next) {
    return sequence.Write(
      next,
      [this](const Duties& frame) {
        if (count >= frames.size()) {
          return -2;
        }
        frames[count] = frame;
        waits_before[count++] = waits;
        if (failures == 0) {
          return 0;
        }
        --failures;
        return -1;
      },
      [this] { ++waits; }
    );
  }
};

void TestAthomStartupAndRepeat() {
  Trace trace{};
  TEST_ASSERT_EQUAL_INT(0, trace.Send({}));
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kRed));
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kRed));
  TEST_ASSERT_EQUAL_UINT32(1, trace.count);
  TEST_ASSERT_EQUAL_UINT32(0, trace.waits);
  TEST_ASSERT_TRUE(trace.frames[0] == kRed);
}

void TestAthomGroupChanges() {
  Trace trace{};
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kRed));
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kWarm));
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kRed));
  TEST_ASSERT_EQUAL_UINT32(5, trace.count);
  TEST_ASSERT_TRUE(trace.frames[1] == Duties{});
  TEST_ASSERT_TRUE(trace.frames[2] == kWarm);
  TEST_ASSERT_TRUE(trace.frames[3] == Duties{});
  TEST_ASSERT_TRUE(trace.frames[4] == kRed);
  TEST_ASSERT_EQUAL_UINT32(0, trace.waits_before[1]);
  TEST_ASSERT_EQUAL_UINT32(1, trace.waits_before[2]);
  TEST_ASSERT_EQUAL_UINT32(1, trace.waits_before[3]);
  TEST_ASSERT_EQUAL_UINT32(2, trace.waits_before[4]);
  TEST_ASSERT_TRUE(athom::kSettleUs * athom::PwmTimer::kFrequencyHz > 1000000);
}

void TestAthomWhiteChanges() {
  Trace trace{};
  constexpr Duties kMid{0, 0, 0, 3890, 3891};
  constexpr Duties kReduced{0, 0, 0, 3890, 0};
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kWarm));
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kMid));
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kWarm));
  TEST_ASSERT_TRUE(trace.frames[1] == kReduced);
  TEST_ASSERT_TRUE(trace.frames[2] == kMid);
  TEST_ASSERT_TRUE(trace.frames[3] == kReduced);
  TEST_ASSERT_TRUE(trace.frames[4] == kWarm);
  TEST_ASSERT_EQUAL_UINT32(1, trace.waits_before[2]);
  TEST_ASSERT_EQUAL_UINT32(2, trace.waits_before[4]);
}

void TestAthomMixedFrameClearsPrevious() {
  Trace trace{};
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kCold));
  const auto mixed{athom::ReferenceProfile::Apply({.red = 1, .white = 65535})};
  TEST_ASSERT_EQUAL_INT(0, trace.Send(mixed));
  TEST_ASSERT_TRUE(trace.frames[1] == Duties{});
  TEST_ASSERT_EQUAL_UINT32(1, trace.waits);
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kRed));
  TEST_ASSERT_EQUAL_UINT32(1, trace.waits_before[2]);
}

void TestAthomFailedDecreaseStopsIncrease() {
  Trace trace{};
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kCold));
  trace.failures = 1;
  TEST_ASSERT_EQUAL_INT(-1, trace.Send(kRed));
  TEST_ASSERT_EQUAL_UINT32(3, trace.count);
  TEST_ASSERT_TRUE(trace.frames[1] == Duties{});
  TEST_ASSERT_TRUE(trace.frames[2] == Duties{});
  TEST_ASSERT_EQUAL_UINT32(1, trace.waits);
}

void TestAthomFailedRecoveryBlocksNewFrames() {
  Trace trace{};
  trace.failures = 3;
  TEST_ASSERT_EQUAL_INT(-1, trace.Send(kRed));
  TEST_ASSERT_EQUAL_INT(-1, trace.Send(kWarm));
  TEST_ASSERT_EQUAL_UINT32(3, trace.count);
  TEST_ASSERT_TRUE(trace.frames[1] == Duties{});
  TEST_ASSERT_TRUE(trace.frames[2] == Duties{});
  TEST_ASSERT_EQUAL_INT(0, trace.Send(kCold));
  TEST_ASSERT_TRUE(trace.frames[3] == Duties{});
  TEST_ASSERT_TRUE(trace.frames[4] == kCold);
  TEST_ASSERT_EQUAL_UINT32(1, trace.waits_before[4]);
}

}  // namespace

int RunAthomSequenceTests() {
  UNITY_BEGIN();

  RUN_TEST(TestAthomStartupAndRepeat);
  RUN_TEST(TestAthomGroupChanges);
  RUN_TEST(TestAthomWhiteChanges);
  RUN_TEST(TestAthomMixedFrameClearsPrevious);
  RUN_TEST(TestAthomFailedDecreaseStopsIncrease);
  RUN_TEST(TestAthomFailedRecoveryBlocksNewFrames);

  return UNITY_END();
}

}  // namespace tests
