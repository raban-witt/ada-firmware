#pragma once

namespace tests {

[[nodiscard]] int RunEasingTests();
[[nodiscard]] int RunInterpolationTests();
[[nodiscard]] int RunFadeTests();
[[nodiscard]] int RunParameterTests();
[[nodiscard]] int RunEngineTests();
[[nodiscard]] int RunSerializationTests();
[[nodiscard]] int RunHeaderTests();
[[nodiscard]] int RunPacketTests();
[[nodiscard]] int RunPingTests();
[[nodiscard]] int RunResponseTests();
[[nodiscard]] int RunLightStateTests();
[[nodiscard]] int RunLightSetTests();
[[nodiscard]] int RunAll();

}  // namespace tests
