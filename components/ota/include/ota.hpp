#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include <esp_err.h>
#include <esp_ota_ops.h>

namespace ota {
[[nodiscard]] esp_err_t ConfirmFirmware();

class Update {
 public:
  Update() noexcept = default;
  ~Update() noexcept;

  Update(const Update&) = delete;
  Update& operator=(const Update&) = delete;

  [[nodiscard]] esp_err_t Begin(std::size_t image_size) noexcept;
  [[nodiscard]] esp_err_t Write(std::span<const std::uint8_t> data) noexcept;
  [[nodiscard]] esp_err_t Finish() noexcept;

 private:
  const esp_partition_t* partition_{nullptr};
  esp_ota_handle_t handle_{};

  std::size_t image_size_{};
  std::size_t bytes_written_{};
};
}  // namespace ota
