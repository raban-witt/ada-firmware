#pragma once

#include <algorithm>
#include <cstdint>
#include <expected>
#include <limits>

#include "cue_slot.hpp"
#include "timing/time.hpp"

namespace receiver {

enum class ReplyError { Peer, Send, Delivery };

struct DurationStats {
  std::uint32_t count{};
  std::uint64_t total_us{};
  std::uint32_t max_us{};
};

struct PrepareStats {
  std::uint32_t received{};
  std::uint32_t queue_dropped{};
  std::uint32_t stored{};
  std::uint32_t duplicates{};
  std::uint32_t rejected{};
  std::uint32_t peer_errors{};
  std::uint32_t send_errors{};
  std::uint32_t ack_failed{};
  std::uint32_t ack_sent{};
  DurationStats queue{};
  DurationStats processing{};
  DurationStats ack{};
};

constexpr void Record(DurationStats& stats, timing::Duration elapsed) noexcept {
  if (elapsed < timing::Duration::zero()) {
    return;
  }
  const auto us{static_cast<std::uint64_t>(elapsed.count())};
  ++stats.count;
  stats.total_us += us;
  if (us > stats.max_us) {
    stats.max_us = static_cast<std::uint32_t>(
      std::min<std::uint64_t>(us, std::numeric_limits<std::uint32_t>::max())
    );
  }
}

constexpr void RecordPrepare(
  PrepareStats& stats, PrepareResult result,
  timing::Duration queue, timing::Duration processing
) noexcept {
  switch (result) {
    case PrepareResult::Stored: ++stats.stored; break;
    case PrepareResult::Duplicate: ++stats.duplicates; break;
    case PrepareResult::Conflict: ++stats.rejected; break;
  }
  Record(stats.queue, queue);
  Record(stats.processing, processing);
}

// Includes responses to rejected prepares. Success is the MAC callback.
constexpr void RecordReply(
  PrepareStats& stats, std::expected<void, ReplyError> result,
  timing::Duration elapsed
) noexcept {
  if (result) {
    ++stats.ack_sent;
  } else {
    switch (result.error()) {
      case ReplyError::Peer: ++stats.peer_errors; break;
      case ReplyError::Send: ++stats.send_errors; break;
      case ReplyError::Delivery: ++stats.ack_failed; break;
    }
  }
  Record(stats.ack, elapsed);
}

}  // namespace receiver
