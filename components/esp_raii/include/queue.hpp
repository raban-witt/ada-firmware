#pragma once

#include <type_traits>
#include <utility>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace esp_raii {
template <typename T, UBaseType_t N>
  requires(std::is_trivially_copyable_v<T> && N > 0)
class Queue {
 public:
  Queue() noexcept = default;

  [[nodiscard]] esp_err_t Init() noexcept {
    if (handle_) {
      return ESP_ERR_INVALID_STATE;
    }

    handle_ = xQueueCreate(N, sizeof(T));
    return handle_ ? ESP_OK : ESP_ERR_NO_MEM;
  }

  ~Queue() noexcept {
    if (handle_ != nullptr) {
      vQueueDelete(handle_);
    }
  }

  Queue(const Queue&) = delete;
  Queue& operator=(const Queue&) = delete;

  Queue(Queue&&) = delete;
  Queue& operator=(Queue&&) = delete;

  [[nodiscard]] bool
  Send(const T& item, TickType_t timeout = 0) const noexcept {
    if (!handle_) {
      return false;
    }
    return xQueueSend(handle_, &item, timeout) == pdTRUE;
  }

  [[nodiscard]] bool
  Receive(T& item, TickType_t timeout = portMAX_DELAY) const noexcept {
    if (!handle_) {
      return false;
    }
    return xQueueReceive(handle_, &item, timeout) == pdTRUE;
  }

 private:
  QueueHandle_t handle_{nullptr};
};

}  // namespace esp_raii
