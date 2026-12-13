#include "mutex.hpp"

#include <cassert>
#include <cstdlib>
#include <utility>

namespace esp_raii {
std::expected<Mutex, esp_err_t> Mutex::Create() {
  const SemaphoreHandle_t handle{xSemaphoreCreateMutex()};
  if (!handle) {
    return std::unexpected{ESP_ERR_NO_MEM};
  }

  return Mutex{handle};
}

Mutex::~Mutex() noexcept {
  if (handle_) {
    assert(xSemaphoreGetMutexHolder(handle_) == nullptr);
    vSemaphoreDelete(handle_);
  }
}

Mutex::Mutex(Mutex &&other) noexcept
    : handle_{std::exchange(other.handle_, nullptr)} {}

void Mutex::lock() noexcept {
  if (handle_ == nullptr) {
    std::abort();
  }

  if (xSemaphoreTake(handle_, portMAX_DELAY) != pdTRUE) {
    std::abort();
  }
}

bool Mutex::try_lock() noexcept {
  if (handle_ == nullptr) {
    std::abort();
  }

  return xSemaphoreTake(handle_, 0) == pdTRUE;
}

void Mutex::unlock() noexcept {
  if (handle_ == nullptr) {
    std::abort();
  }

  assert(xSemaphoreGetMutexHolder(handle_) == xTaskGetCurrentTaskHandle());

  if (xSemaphoreGive(handle_) != pdTRUE) {
    std::abort();
  }
}
} // namespace esp_raii
