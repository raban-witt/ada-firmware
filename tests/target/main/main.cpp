#include <esp_log.h>

#include "tests.hpp"

namespace {

constexpr char kTag[]{"Tests"};

}  // namespace

extern "C" void app_main() {
  const auto failures{tests::RunAll()};

  if (failures != 0) {
    ESP_LOGE(kTag, "%d tests failed", failures);
    return;
  }

  ESP_LOGI(kTag, "All tests passed");
}
