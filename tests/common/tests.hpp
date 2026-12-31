#pragma once

namespace tests {

[[nodiscard]] int RunEasingTests();
[[nodiscard]] int RunEasingCacheTests();
[[nodiscard]] int RunInterpolationTests();
[[nodiscard]] int RunTimelineTests();
[[nodiscard]] int RunFadeTests();
[[nodiscard]] int RunParameterTests();
[[nodiscard]] int RunUpdateTests();
[[nodiscard]] int RunLiveMappingTests();
[[nodiscard]] int RunValueSourceTests();
[[nodiscard]] int RunActiveTransitionTests();
[[nodiscard]] int RunSignalStoreTests();
[[nodiscard]] int RunParameterStateTests();
[[nodiscard]] int RunProfileEngineTests();
[[nodiscard]] int RunEngineTests();
[[nodiscard]] int RunSerializationTests();
[[nodiscard]] int RunHeaderTests();
[[nodiscard]] int RunPacketTests();
[[nodiscard]] int RunPingTests();
[[nodiscard]] int RunResponseTests();
[[nodiscard]] int RunLightStateTests();
[[nodiscard]] int RunLightUpdateTests();
[[nodiscard]] int RunPrepareTests();
[[nodiscard]] int RunGoTests();
[[nodiscard]] int RunCueSlotTests();
[[nodiscard]] int RunPrepareStatsTests();
[[nodiscard]] int RunGoStatsTests();
[[nodiscard]] int RunReplySenderTests();
[[nodiscard]] int RunMembershipTests();
[[nodiscard]] int RunDutyTests();
[[nodiscard]] int RunProbeTests();
[[nodiscard]] int RunAthomOutputTests();
[[nodiscard]] int RunAthomSequenceTests();
[[nodiscard]] int RunAthomSessionTests();
[[nodiscard]] int RunAthomCommandTests();
[[nodiscard]] int RunControllerPreparationTests();
[[nodiscard]] int RunControllerCueTests();
[[nodiscard]] int RunControllerRadioTests();
[[nodiscard]] int RunSerialTests();
[[nodiscard]] int RunTimeTests();
[[nodiscard]] int RunAll();

}  // namespace tests
