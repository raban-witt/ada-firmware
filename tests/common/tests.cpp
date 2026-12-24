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
  failures += RunEngineTests();
  failures += RunSerializationTests();
  failures += RunHeaderTests();
  return failures;
}

}  // namespace tests
