#pragma once

namespace tests {

[[nodiscard]] int RunEasingTests();
[[nodiscard]] int RunInterpolationTests();
[[nodiscard]] int RunFadeTests();
[[nodiscard]] int RunParameterTests();
[[nodiscard]] int RunEngineTests();
[[nodiscard]] int RunSerializationTests();
[[nodiscard]] int RunHeaderTests();
[[nodiscard]] int RunAll();

}  // namespace tests
