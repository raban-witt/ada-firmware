#include "controller/radio.hpp"

#include <atomic>
#include <utility>

namespace controller {

std::expected<Radio, esp_err_t> Radio::Create() noexcept {
  // The queues and callbacks are shared for the lifetime of the firmware.
  static std::atomic_flag attempted{};
  if (attempted.test_and_set()) {
    return std::unexpected{ESP_ERR_INVALID_STATE};
  }

  if (const auto result{Initialize()}; result != ESP_OK) {
    return std::unexpected{result};
  }

  return std::expected<Radio, esp_err_t>{std::in_place, ConstructionKey{}};
}

}  // namespace controller
