#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <esp_err.h>
#include <esp_now.h>

namespace espnow {

using MacAddress = std::array<std::uint8_t, ESP_NOW_ETH_ALEN>;
using MacAddressView = std::span<const std::uint8_t, ESP_NOW_ETH_ALEN>;
using PayloadView = std::span<const std::uint8_t>;

inline constexpr MacAddress kBroadcastMac{0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
inline constexpr std::size_t kMaxPayloadSize{250};

struct ReceivedPacket {
  MacAddress source{};
  MacAddress destination{};

  std::array<std::uint8_t, kMaxPayloadSize> data{};
  std::size_t size{};

  [[nodiscard]] PayloadView payload() const noexcept {
    return {data.data(), size};
  }
};

struct OutgoingPacket {
  MacAddress destination{};
  std::array<std::uint8_t, kMaxPayloadSize> data{};
  std::size_t size{};

  [[nodiscard]] PayloadView payload() const noexcept {
    return {data.data(), size};
  }
};

void InitWifi();
void InitEspNow();

[[nodiscard]] bool CopyReceivedPacket(const esp_now_recv_info_t *info,
                                      const std::uint8_t *data, int len,
                                      ReceivedPacket &packet) noexcept;

[[nodiscard]] esp_err_t SendAndWait(MacAddressView destination,
                                    PayloadView payload) noexcept;

} // namespace espnow
