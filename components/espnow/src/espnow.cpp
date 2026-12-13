#include "espnow.hpp"

#include <algorithm>
#include <cstdlib>

#include <esp_err.h>
#include <esp_event.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace espnow {
void InitWifi() {
  ESP_ERROR_CHECK(esp_event_loop_create_default());

  wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();

  ESP_ERROR_CHECK(esp_wifi_init(&config));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_start());
  ESP_ERROR_CHECK(esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE));
}

void InitEspNow() {
  ESP_ERROR_CHECK(esp_now_init());

  esp_now_peer_info_t peer{};

  peer.channel = 0;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;

  std::ranges::copy(kBroadcastMac, peer.peer_addr);
  ESP_ERROR_CHECK(esp_now_add_peer(&peer));
}

bool CopyReceivedPacket(const esp_now_recv_info_t *info,
                        const std::uint8_t *data, int len,
                        ReceivedPacket &packet) noexcept {
  if (!info || !data || !info->src_addr || !info->des_addr) {
    return false;
  }

  if (len <= 0 || static_cast<std::size_t>(len) > kMaxPayloadSize) {
    return false;
  }

  packet.size = static_cast<std::size_t>(len);
  std::copy_n(info->src_addr, ESP_NOW_ETH_ALEN, packet.source.begin());
  std::copy_n(info->des_addr, ESP_NOW_ETH_ALEN, packet.destination.begin());
  std::copy_n(data, packet.size, packet.data.begin());

  return true;
}

esp_err_t SendAndWait(MacAddressView destination,
                      PayloadView payload) noexcept {
  const auto result{
      esp_now_send(destination.data(), payload.data(), payload.size())};

  if (result != ESP_OK) {
    return result;
  }

  std::uint32_t status{};

  if (xTaskNotifyWait(0, 0, &status, portMAX_DELAY) != pdTRUE) {
    std::abort();
  }

  return status == ESP_NOW_SEND_SUCCESS ? ESP_OK : ESP_FAIL;
}
} // namespace espnow
