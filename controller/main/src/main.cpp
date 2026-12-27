#include <esp_err.h>
#include <esp_log.h>
#include <nvs_flash.h>

#include "controller/application.hpp"
#include "controller/hardware.hpp"
#include "controller/session.hpp"

namespace {

constexpr char kTag[]{"Controller"};
using Policy = controller::ControllerPolicy;

}  // namespace

extern "C" void app_main() {
  ESP_ERROR_CHECK(nvs_flash_init());

  const auto session{controller::StartSession()};
  if (!session) {
    ESP_LOGE(
      kTag,
      "Cannot reserve session (%s, 0x%x). Prepare disabled.",
      esp_err_to_name(session.error()),
      static_cast<unsigned>(session.error())
    );
  }

  if (const auto result{Policy::Radio::Init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "Radio init failed: %s", esp_err_to_name(result));
    return;
  }
  if (const auto result{Policy::Serial::Init()}; result != ESP_OK) {
    ESP_LOGE(kTag, "USB init failed: %s", esp_err_to_name(result));
    return;
  }

  ESP_LOGI(kTag, "Ready. Use ping or ping all over native USB.");
  static controller::Application<Policy> application{session.value_or(0)};
  application.Run();
  ESP_LOGE(kTag, "USB communication stopped. Reset S3.");
}
