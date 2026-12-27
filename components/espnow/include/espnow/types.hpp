#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace espnow {

inline constexpr std::size_t kMacAddressLength{6};
inline constexpr std::size_t kMaxPayloadSize{250};

using MacAddress = std::array<std::uint8_t, kMacAddressLength>;
using MacAddressView = std::span<const std::uint8_t, kMacAddressLength>;
using PayloadView = std::span<const std::uint8_t>;

inline constexpr MacAddress kBroadcastMac{0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

[[nodiscard]] constexpr bool IsUnicast(
  const MacAddress& address
) noexcept {
  return address != MacAddress{} && (address.front() & 1u) == 0;
}

}  // namespace espnow
