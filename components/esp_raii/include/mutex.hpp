#pragma once

#include <expected>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace esp_raii {
class Mutex {
public:
  [[nodiscard]] static std::expected<Mutex, esp_err_t> Create();

  // Precondition: No task holds, waits for, or accesses the mutex.
  ~Mutex() noexcept;

  Mutex(const Mutex &) = delete;
  Mutex &operator=(const Mutex &) = delete;

  Mutex(Mutex &&) noexcept;
  Mutex &operator=(Mutex &&) = delete;

  void lock() noexcept;
  [[nodiscard]] bool try_lock() noexcept;
  void unlock() noexcept;

private:
  explicit Mutex(SemaphoreHandle_t handle) noexcept : handle_{handle} {}
  SemaphoreHandle_t handle_{nullptr};
};
} // namespace esp_raii
