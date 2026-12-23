#include <cstdlib>

#include "tests.hpp"

int main() {
  return tests::RunAll() == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
