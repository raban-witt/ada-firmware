#include "tests.hpp"

#include <unity.h>

extern "C" void setUp() {}

extern "C" void tearDown() {}

namespace tests {

int RunAll() {
  int failures{RunEasingTests()};
  failures += RunInterpolationTests();
  failures += RunFadeTests();
  return failures;
}

}  // namespace tests
