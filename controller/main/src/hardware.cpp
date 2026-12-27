#include "controller/hardware.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>

#include <driver/usb_serial_jtag.h>
#include <esp_check.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "espnow.hpp"
#include "protocol/header.hpp"
#include "queue.hpp"

namespace controller {
namespace {

constexpr char kTag[]{"Hardware"};
constexpr std::uint32_t kUsbBufferSize{512};
constexpr auto kSendTimeout{pdMS_TO_TICKS(1000)};
constexpr auto kDiscoveryTimeout{pdMS_TO_TICKS(600)};

esp_raii::Queue<Reply, kReplyDepth> reply_queue;
esp_raii::Queue<bool, 1> send_queue;

std::atomic<bool> overflow{};

void OnSent(const esp_now_send_info_t*, esp_now_send_status_t status) noexcept {
  (void)send_queue.Send(status == ESP_NOW_SEND_SUCCESS);
}

void OnReceive(
  const esp_now_recv_info_t* info,
  const std::uint8_t* data,
  int length
) noexcept {
  const auto received_at{timing::Now()};

  if (!info || !info->src_addr || !data ||
      length != static_cast<int>(protocol::kHeaderLength)) {
    return;
  }

  const auto header{
    protocol::DecodeHeader(protocol::HeaderView{data, protocol::kHeaderLength})
  };

  if (!header || !protocol::IsResponse(header->command_id)) {
    return;
  }

  espnow::MacAddress source{};
  std::copy_n(info->src_addr, source.size(), source.begin());

  if (!reply_queue.Send(
        {source, header->packet_id, header->command_id, received_at}
      )) {
    overflow.store(true);
  }
}

}  // namespace

esp_err_t EspNow::Init() noexcept {
  // Shared by all users of the physical interface, even across policies.
  static std::atomic_flag attempted{};
  if (attempted.test_and_set()) {
    return ESP_ERR_INVALID_STATE;
  }

  ESP_RETURN_ON_ERROR(reply_queue.Init(), kTag, "Reply queue init failed");
  ESP_RETURN_ON_ERROR(send_queue.Init(), kTag, "Send queue init failed");
  ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "Network init failed");
  ESP_RETURN_ON_ERROR(espnow::InitWifi(), kTag, "Wi-Fi setup failed");
  ESP_RETURN_ON_ERROR(espnow::InitEspNow(), kTag, "ESP-NOW setup failed");
  ESP_RETURN_ON_ERROR(
    esp_now_register_send_cb(OnSent), kTag, "Send callback registration failed"
  );
  return esp_now_register_recv_cb(OnReceive);
}

bool EspNow::Receive(Reply& reply) noexcept {
  return reply_queue.Receive(reply, 0);
}

bool EspNow::AddPeer(const espnow::MacAddress& address) {
  esp_now_peer_info_t peer{};
  peer.ifidx = WIFI_IF_STA;
  std::ranges::copy(address, peer.peer_addr);
  return esp_now_add_peer(&peer) == ESP_OK;
}

bool EspNow::RemovePeer(const espnow::MacAddress& address) {
  return esp_now_del_peer(address.data()) == ESP_OK;
}

void EspNow::ClearOverflow() noexcept {
  overflow.store(false);
}

bool EspNow::Overflowed() noexcept {
  return overflow.load();
}

void EspNow::WaitForReplies() {
  vTaskDelay(kDiscoveryTimeout);
}

std::expected<void, SendError> EspNow::Send(
  const espnow::MacAddress& address, espnow::PayloadView data
) {
  if (const auto result{esp_now_send(address.data(), data.data(), data.size())};
      result != ESP_OK) {
    ESP_LOGE(kTag, "Cannot send packet: %s", esp_err_to_name(result));
    return std::unexpected{SendError::Retryable};
  }

  bool success{};
  if (!send_queue.Receive(success, kSendTimeout)) {
    // A late callback cannot be assigned to a subsequent command.
    ESP_LOGE(kTag, "Missing send callback. Reset S3.");
    return std::unexpected{SendError::Fault};
  }

  if (!success) {
    ESP_LOGE(kTag, "Transmission failed");
    return std::unexpected{SendError::Retryable};
  }

  return {};
}

esp_err_t UsbSerial::Init() noexcept {
  usb_serial_jtag_driver_config_t config{};
  config.tx_buffer_size = kUsbBufferSize;
  config.rx_buffer_size = kUsbBufferSize;
  return usb_serial_jtag_driver_install(&config);
}

int UsbSerial::Read(std::span<std::uint8_t> bytes, bool pending) {
  return usb_serial_jtag_read_bytes(
    bytes.data(), bytes.size(), pending ? 1 : portMAX_DELAY
  );
}

void UsbSerial::Write(std::span<const std::uint8_t> reply) {
  const auto written{usb_serial_jtag_write_bytes(
    reply.data(), reply.size(), pdMS_TO_TICKS(500)
  )};
  if (written != static_cast<int>(reply.size())) {
    ESP_LOGE(kTag, "USB reply failed");
  }
}

}  // namespace controller
