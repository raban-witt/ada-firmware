#pragma once

#include <array>
#include <cstdint>

namespace groups {

class Membership {
 public:
  using Bitmap = std::array<std::uint8_t, 32>;

  constexpr Membership() = default;

  explicit constexpr Membership(const Bitmap& bitmap) noexcept : data_{bitmap} {
    data_[0] &= 0b11111110;
  }

  constexpr void Add(std::uint8_t group_id) noexcept {
    data_[group_id / 8] |= BitMask(group_id);
  }

  constexpr void Remove(std::uint8_t group_id) noexcept {
    data_[group_id / 8] &= ~BitMask(group_id);
  }

  constexpr void Clear() noexcept {
    data_.fill(0);
  }

  [[nodiscard]] constexpr bool Contains(std::uint8_t group_id) const noexcept {
    return (data_[group_id / 8] & BitMask(group_id)) != 0;
  }

  [[nodiscard]] constexpr const Bitmap& bitmap() const noexcept {
    return data_;
  }

 private:
  [[nodiscard]] static constexpr std::uint8_t BitMask(
    std::uint8_t group_id
  ) noexcept {
    if (group_id == 0) {
      return 0;
    }

    return static_cast<std::uint8_t>(1u << (group_id % 8));
  }

  Bitmap data_{};
};

}  // namespace groups
