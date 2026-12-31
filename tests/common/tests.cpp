#include "tests.hpp"

#include <unity.h>

extern "C" void setUp() {}

extern "C" void tearDown() {}

namespace tests {

int RunAll() {
  int failures{RunEasingTests()};
  failures += RunEasingCacheTests();
  failures += RunInterpolationTests();
  failures += RunTimelineTests();
  failures += RunFadeTests();
  failures += RunParameterTests();
  failures += RunUpdateTests();
  failures += RunLiveMappingTests();
  failures += RunValueSourceTests();
  failures += RunActiveTransitionTests();
  failures += RunSignalStoreTests();
  failures += RunParameterStateTests();
  failures += RunProfileEngineTests();
  failures += RunEngineTests();
  failures += RunSerializationTests();
  failures += RunHeaderTests();
  failures += RunPacketTests();
  failures += RunPingTests();
  failures += RunResponseTests();
  failures += RunLightStateTests();
  failures += RunLightUpdateTests();
  failures += RunPrepareTests();
  failures += RunGoTests();
  failures += RunCueSlotTests();
  failures += RunPrepareStatsTests();
  failures += RunGoStatsTests();
  failures += RunReplySenderTests();
  failures += RunMembershipTests();
  failures += RunDutyTests();
  failures += RunProbeTests();
  failures += RunAthomOutputTests();
  failures += RunAthomSequenceTests();
  failures += RunAthomSessionTests();
  failures += RunAthomCommandTests();
  failures += RunControllerPreparationTests();
  failures += RunControllerCueTests();
  failures += RunControllerRadioTests();
  failures += RunSerialTests();
  failures += RunTimeTests();
  return failures;
}

}  // namespace tests
