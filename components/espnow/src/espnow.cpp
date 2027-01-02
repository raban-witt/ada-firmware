#include "espnow.hpp"

#include <algorithm>

#include <esp_check.h>
#include <esp_err.h>
#include <esp_event.h>
#include <esp_now.h>
#include <esp_wifi.h>

namespace espnow {
namespace {

constexpr char kTag[]{"EspNow"};

}  // namespace

esp_err_t InitWifi() noexcept {
  ESP_RETURN_ON_ERROR(
    esp_event_loop_create_default(), kTag, "Event loop creation failed"
  );

  wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();

  ESP_RETURN_ON_ERROR(esp_wifi_init(&config), kTag, "Wi-Fi init failed");
  ESP_RETURN_ON_ERROR(
    esp_wifi_set_storage(WIFI_STORAGE_RAM), kTag, "Wi-Fi storage setup failed"
  );
  ESP_RETURN_ON_ERROR(
    esp_wifi_set_mode(WIFI_MODE_STA), kTag, "Wi-Fi mode setup failed"
  );
  ESP_RETURN_ON_ERROR(esp_wifi_start(), kTag, "Wi-Fi start failed");
  return esp_wifi_set_channel(kChannel, WIFI_SECOND_CHAN_NONE);
}

esp_err_t InitEspNow() noexcept {
  ESP_RETURN_ON_ERROR(esp_now_init(), kTag, "ESP-NOW init failed");

  esp_now_peer_info_t peer{};

  peer.channel = 0;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;

  std::ranges::copy(kBroadcastMac, peer.peer_addr);
  return esp_now_add_peer(&peer);
}

std::optional<ReceivedPacketView> ReceivedPacketView::Create(
  const esp_now_recv_info_t* info,
  const std::uint8_t* data,
  int len
) noexcept {
  if (!info || !data || !info->src_addr || !info->des_addr) {
    return std::nullopt;
  }

  if (len <= 0 || static_cast<std::size_t>(len) > kMaxPayloadSize) {
    return std::nullopt;
  }

  return ReceivedPacketView{
    MacAddressView{info->src_addr, kMacAddressLength},
    MacAddressView{info->des_addr, kMacAddressLength},
    PayloadView{data, static_cast<std::size_t>(len)},
  };
}

void ReceivedPacketView::CopyTo(ReceivedPacket& packet) const noexcept {
  packet.size = payload_.size();
  std::ranges::copy(source_, packet.source.begin());
  std::ranges::copy(destination_, packet.destination.begin());
  std::ranges::copy(payload_, packet.data.begin());
}

}  // namespace espnow
