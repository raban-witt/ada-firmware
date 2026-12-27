#include <cstdlib>
#include <string_view>

#include "tests.hpp"

int main(int argc, char** argv) {
  if (argc == 2 && std::string_view{argv[1]} == "--radio-init-failure") {
    return tests::RunControllerRadioTests(true) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  return tests::RunAll() == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
