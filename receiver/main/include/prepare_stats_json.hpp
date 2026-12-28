#pragma once

#include <array>
#include <cinttypes>
#include <cstdio>
#include <string_view>

#include "prepare_stats.hpp"

namespace receiver {

using PrepareStatsJson = std::array<char, 768>;

// Fixed schema and integer values only. Never return truncated JSON.
[[nodiscard]] inline std::string_view FormatPrepareStats(
  PrepareStatsJson& buffer, const PrepareStats& s
) noexcept {
  const int size{std::snprintf(
    buffer.data(), buffer.size(),
    "{\"prepare\":{\"received\":%" PRIu32 ",\"queue_dropped\":%" PRIu32
    ",\"stored\":%" PRIu32 ",\"duplicates\":%" PRIu32 ",\"rejected\":%" PRIu32
    ",\"peer_errors\":%" PRIu32 ",\"send_errors\":%" PRIu32
    ",\"ack_failed\":%" PRIu32 ",\"ack_sent\":%" PRIu32
    ",\"rssi\":{\"window\":%" PRIu32 ",\"count\":%" PRIu32
    ",\"total_dbm\":%" PRId64 ",\"min_dbm\":%d,\"max_dbm\":%d}"
    ",\"queue\":{\"count\":%" PRIu32 ",\"total_us\":%" PRIu64 ",\"max_us\":%" PRIu32 "}"
    ",\"processing\":{\"count\":%" PRIu32 ",\"total_us\":%" PRIu64 ",\"max_us\":%" PRIu32 "}"
    ",\"ack\":{\"count\":%" PRIu32 ",\"total_us\":%" PRIu64 ",\"max_us\":%" PRIu32 "}}}\n",
    s.received, s.queue_dropped, s.stored, s.duplicates, s.rejected,
    s.peer_errors, s.send_errors, s.ack_failed, s.ack_sent,
    s.rssi.window, s.rssi.count, s.rssi.total_dbm, s.rssi.min_dbm, s.rssi.max_dbm,
    s.queue.count, s.queue.total_us, s.queue.max_us,
    s.processing.count, s.processing.total_us, s.processing.max_us,
    s.ack.count, s.ack.total_us, s.ack.max_us
  )};
  if (size < 0 || static_cast<std::size_t>(size) >= buffer.size()) {
    return {};
  }
  return {buffer.data(), static_cast<std::size_t>(size)};
}

}  // namespace receiver
