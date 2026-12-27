#include <driver/usb_serial_jtag.h>
#include <esp_err.h>
#include <esp_log.h>
#include <nvs_flash.h>

#include "controller/application.hpp"
#include "controller/radio.hpp"
#include "controller/session.hpp"

namespace {

constexpr char kTag[]{"Controller"};
constexpr std::uint32_t kUsbBufferSize{512};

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

  auto radio{controller::Radio::Create()};
  if (!radio) {
    ESP_LOGE(
      kTag,
      "Radio initialization failed (%s, 0x%x). Reset S3.",
      esp_err_to_name(radio.error()),
      static_cast<unsigned>(radio.error())
    );
    return;
  }

  usb_serial_jtag_driver_config_t config{};
  config.tx_buffer_size = kUsbBufferSize;
  config.rx_buffer_size = kUsbBufferSize;
  ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));

  ESP_LOGI(kTag, "Ready. Use ping or ping all over native USB.");
  controller::Application application{*radio, session.value_or(0)};
  application.Run();
}
