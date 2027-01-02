#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "espnow/types.hpp"
#include "protocol/header.hpp"
#include "protocol/serialization.hpp"
#include "timing/time.hpp"

namespace controller {

// Single writer and reader on the application task. The Wi-Fi callback
// only passes its timestamp through the existing completion queue.
class TxTrace {
 public:
  enum class Operation : std::uint8_t { Add, Remove, Send };
  enum class Result : std::uint8_t { Ok, Rejected, Failed, Timeout };

  static constexpr std::size_t kCapacity{64};
  static constexpr std::size_t kRecordSize{5 + espnow::kMacAddressLength + 20};

  struct Times {
    timing::LocalTime start;
    timing::LocalTime returned;
    timing::LocalTime resumed{returned};
    timing::LocalTime end{resumed};
    std::optional<timing::LocalTime> callback{};
  };

  void Record(
    Operation operation, Result result, const espnow::MacAddress& address,
    const Times& stamps, espnow::PayloadView packet = {}
  ) noexcept {
    if (!active_) {
      return;
    }
    if (count_ == kCapacity) {
      ++dropped_;
      return;
    }
    auto& row{rows_[count_++]};
    row[0] = std::to_underlying(operation);
    row[1] = std::to_underlying(result);
    protocol::Header header{};
    if (packet.size() >= protocol::Header::kLength) {
      const auto bytes{packet.first<protocol::Header::kLength>()};
      header = protocol::Header::Decode(bytes).value_or(header);
    }
    row[2] = std::to_underlying(header.command_id);
    protocol::WriteUint16LE(row, 3, header.packet_id);
    std::ranges::copy(address, row.begin() + 5);
    const auto& [start, returned, resumed, end, callback] = stamps;
    auto times{std::span{row}.last<20>()};
    // Short captures. The callback may precede the API return.
    protocol::WriteUint32LE(times, 0, Micros(start - origin_));
    protocol::WriteUint32LE(times, 4, Micros(returned - start));
    protocol::WriteUint32LE(times, 8, callback ? Micros(*callback - start) : 0);
    protocol::WriteUint32LE(times, 12, Micros(resumed - returned));
    protocol::WriteUint32LE(times, 16, Micros(end - resumed));
  }

  // Return the number of response bytes after the USB status byte.
  [[nodiscard]] std::optional<std::size_t> Handle(
    std::span<const std::uint8_t> request, std::span<std::uint8_t> output
  ) noexcept {
    if (request.size() == 1 && request[0] == 1) {
      count_ = 0;
      dropped_ = 0;
      origin_ = timing::Now();
      active_ = true;
      return 0;
    }
    if (request.size() == 1 && request[0] == 2 && output.size() >= 5) {
      active_ = false;
      output[0] = count_;
      protocol::WriteUint32LE(output, 1, dropped_);
      return 5;
    }
    if (!active_ && request.size() == 2 && request[0] == 3 &&
        request[1] < count_ && output.size() >= kRecordSize) {
      std::ranges::copy(rows_[request[1]], output.begin());
      return kRecordSize;
    }
    return std::nullopt;
  }

 private:
  static constexpr std::uint32_t Micros(timing::Duration duration) noexcept {
    return static_cast<std::uint32_t>(duration.count());
  }

  std::array<std::array<std::uint8_t, kRecordSize>, kCapacity> rows_{};
  timing::LocalTime origin_{};
  std::uint32_t dropped_{};
  std::uint8_t count_{};
  bool active_{};
};

inline TxTrace tx_trace;

}  // namespace controller
