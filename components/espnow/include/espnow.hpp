#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <esp_err.h>
#include <esp_now.h>

#include "espnow/types.hpp"  // IWYU pragma: export

namespace espnow {

// All ESP-NOW stations and co-located access points must agree.
inline constexpr std::uint8_t kChannel{11};
static_assert(kChannel >= 1 && kChannel <= 11);

static_assert(kMacAddressLength == ESP_NOW_ETH_ALEN);

struct ReceivedPacket {
  MacAddress source{};
  MacAddress destination{};

  std::array<std::uint8_t, kMaxPayloadSize> data{};
  std::size_t size{};

  [[nodiscard]] PayloadView payload() const noexcept {
    return {data.data(), size};
  }
};

[[nodiscard]] esp_err_t InitWifi() noexcept;
[[nodiscard]] esp_err_t InitEspNow() noexcept;

[[nodiscard]] bool CopyReceivedPacket(
  const esp_now_recv_info_t* info,
  const std::uint8_t* data,
  int len,
  ReceivedPacket& packet
) noexcept;
}  // namespace espnow
