#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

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


// Borrows the driver's buffers only for the duration of the receive callback.
class ReceivedPacketView {
 public:
  [[nodiscard]] static std::optional<ReceivedPacketView> Create(
    const esp_now_recv_info_t* info,
    const std::uint8_t* data,
    int len
  ) noexcept;

  [[nodiscard]] constexpr MacAddressView source() const noexcept {
    return source_;
  }

  [[nodiscard]] constexpr MacAddressView destination() const noexcept {
    return destination_;
  }

  [[nodiscard]] constexpr PayloadView payload() const noexcept {
    return payload_;
  }

  void CopyTo(ReceivedPacket& packet) const noexcept;

 private:
  constexpr ReceivedPacketView(
    MacAddressView source,
    MacAddressView destination,
    PayloadView payload
  ) noexcept
    : source_{source}, destination_{destination}, payload_{payload} {}

  MacAddressView source_;
  MacAddressView destination_;
  PayloadView payload_;
};

}  // namespace espnow
