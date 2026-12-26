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
[[nodiscard]] int RunLightSetTests();
[[nodiscard]] int RunFadeToTests();
[[nodiscard]] int RunFadeFromToTests();
[[nodiscard]] int RunMembershipTests();
[[nodiscard]] int RunDutyTests();
[[nodiscard]] int RunProbeTests();
[[nodiscard]] int RunAthomOutputTests();
[[nodiscard]] int RunAthomSequenceTests();
[[nodiscard]] int RunAthomSessionTests();
[[nodiscard]] int RunAthomCommandTests();
[[nodiscard]] int RunSerialTests();
[[nodiscard]] int RunTimeTests();
[[nodiscard]] int RunAll();

}  // namespace tests
