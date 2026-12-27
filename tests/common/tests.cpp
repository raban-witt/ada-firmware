#include "tests.hpp"

#include <unity.h>

extern "C" void setUp() {}

extern "C" void tearDown() {}

namespace tests {

int RunAll() {
  int failures{RunEasingTests()};
  failures += RunInterpolationTests();
  failures += RunFadeTests();
  failures += RunParameterTests();
  failures += RunUpdateTests();
  failures += RunEngineTests();
  failures += RunSerializationTests();
  failures += RunHeaderTests();
  failures += RunPacketTests();
  failures += RunPingTests();
  failures += RunResponseTests();
  failures += RunLightStateTests();
  failures += RunLightUpdateTests();
  failures += RunLightSetTests();
  failures += RunFadeToTests();
  failures += RunFadeFromToTests();
  failures += RunPrepareTests();
  failures += RunGoTests();
  failures += RunCueSlotTests();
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
