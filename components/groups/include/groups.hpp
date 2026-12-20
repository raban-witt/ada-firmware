#pragma once

#include <array>
#include <cstdint>

#include <esp_err.h>

namespace groups {

class Membership {
 public:
  void Add(std::uint8_t group_id) noexcept;
  void Remove(std::uint8_t group_id) noexcept;
  void Clear() noexcept;

  [[nodiscard]] bool contains(std::uint8_t group_id) const noexcept;

  [[nodiscard]] esp_err_t Load();
  [[nodiscard]] esp_err_t Save() const;

 private:
  std::array<std::uint8_t, 32> data_{};
};

}  // namespace groups
