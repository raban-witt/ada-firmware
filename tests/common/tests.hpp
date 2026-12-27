#pragma once

namespace tests {

[[nodiscard]] int RunEasingTests();
[[nodiscard]] int RunInterpolationTests();
[[nodiscard]] int RunFadeTests();
[[nodiscard]] int RunParameterTests();
[[nodiscard]] int RunUpdateTests();
[[nodiscard]] int RunEngineTests();
[[nodiscard]] int RunSerializationTests();
[[nodiscard]] int RunHeaderTests();
[[nodiscard]] int RunPacketTests();
[[nodiscard]] int RunPingTests();
[[nodiscard]] int RunResponseTests();
[[nodiscard]] int RunLightStateTests();
[[nodiscard]] int RunLightUpdateTests();
[[nodiscard]] int RunLightSetTests();
[[nodiscard]] int RunFadeToTests();
[[nodiscard]] int RunFadeFromToTests();
[[nodiscard]] int RunPrepareTests();
[[nodiscard]] int RunGoTests();
[[nodiscard]] int RunCueSlotTests();
[[nodiscard]] int RunMembershipTests();
[[nodiscard]] int RunDutyTests();
[[nodiscard]] int RunProbeTests();
[[nodiscard]] int RunAthomOutputTests();
[[nodiscard]] int RunAthomSequenceTests();
[[nodiscard]] int RunAthomSessionTests();
[[nodiscard]] int RunAthomCommandTests();
[[nodiscard]] int RunControllerCueTests();
[[nodiscard]] int RunControllerRadioTests(bool fail_initialization = false);
[[nodiscard]] int RunSerialTests();
[[nodiscard]] int RunTimeTests();
[[nodiscard]] int RunAll();

}  // namespace tests
