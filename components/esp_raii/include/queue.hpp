#pragma once

#include <cstdlib>
#include <type_traits>
#include <utility>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace esp_raii {
template <typename T, UBaseType_t N>
  requires(std::is_trivially_copyable_v<T> && N > 0)
class Queue {
public:
  Queue() noexcept = default;

  void Init() noexcept {
    if (handle_) {
      std::abort();
    }

    handle_ = xQueueCreate(N, sizeof(T));

    if (!handle_) {
      std::abort();
    }
  }

  ~Queue() noexcept {
    if (handle_ != nullptr) {
      vQueueDelete(handle_);
    }
  }

  Queue(const Queue &) = delete;
  Queue &operator=(const Queue &) = delete;

  Queue(Queue &&other) noexcept
      : handle_{std::exchange(other.handle_, nullptr)} {}
  Queue &operator=(Queue &&) = delete;

  [[nodiscard]] bool Send(const T &item,
                          TickType_t timeout = 0) const noexcept {
    if (!handle_) {
      return false;
    }
    return xQueueSend(handle_, &item, timeout) == pdTRUE;
  }

  [[nodiscard]] bool
  Receive(T &item, TickType_t timeout = portMAX_DELAY) const noexcept {
    if (!handle_) {
      return false;
    }
    return xQueueReceive(handle_, &item, timeout) == pdTRUE;
  }

  [[nodiscard]] QueueHandle_t native_handle() const noexcept { return handle_; }

private:
  QueueHandle_t handle_{nullptr};
};

} // namespace esp_raii
