#include "controller/session.hpp"

#include <limits>

#include <nvs_handle.hpp>

namespace controller {
namespace {

constexpr char kNvsNamespace[]{"ada"};
constexpr char kSessionKey[]{"session"};

}  // namespace

std::expected<protocol::SessionId, esp_err_t> StartSession() noexcept {
  esp_err_t result{ESP_OK};
  const auto handle{
    nvs::open_nvs_handle(kNvsNamespace, NVS_READWRITE, &result)
  };
  if (result != ESP_OK) {
    return std::unexpected{result};
  }

  protocol::SessionId previous{};
  result = handle->get_item(kSessionKey, previous);
  if (result != ESP_OK && result != ESP_ERR_NVS_NOT_FOUND) {
    return std::unexpected{result};
  }

  // Never reuse a session ID after the counter is exhausted.
  if (previous == std::numeric_limits<protocol::SessionId>::max()) {
    return std::unexpected{ESP_ERR_INVALID_STATE};
  }

  const protocol::SessionId next{previous + 1};
  result = handle->set_item(kSessionKey, next);
  if (result != ESP_OK) {
    return std::unexpected{result};
  }

  result = handle->commit();
  if (result != ESP_OK) {
    return std::unexpected{result};
  }

  return next;
}

}  // namespace controller
