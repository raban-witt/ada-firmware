#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>

#include "controller/preparation.hpp"
#include "controller/reply.hpp"
#include "espnow/types.hpp"
#include "light/update.hpp"
#include "protocol/prepare.hpp"
#include "timing/time.hpp"

namespace controller {

inline constexpr std::size_t kMaxCueEntries{64};

struct CueEntry {
  espnow::MacAddress address;
  light::Update update;
};

struct CueProgress {
  std::size_t total{};
  std::size_t ready{};
  std::size_t unconfirmed{};
};

using CueState = PreparationState;

class Cue {
 public:
  explicit constexpr Cue(protocol::SessionId session) : key_{session, 0} {}

  [[nodiscard]] CueState state() const noexcept {
    if (preparation_.state() == PreparationState::Ready &&
        progress_.unconfirmed != 0) {
      return CueState::Unconfirmed;
    }
    return preparation_.state();
  }

  [[nodiscard]] protocol::CueKey key() const noexcept { return key_; }

  [[nodiscard]] bool has_session_capacity() const noexcept {
    return key_.session_id && key_.cue_id != std::numeric_limits<protocol::CueId>::max();
  }

  [[nodiscard]] CueProgress progress() const noexcept { return progress_; }

  [[nodiscard]] unsigned attempts() const noexcept { return attempts_; }

  // First attempt of the cue to the final ACK, only for a complete success.
  [[nodiscard]] std::optional<timing::Duration> latency() const noexcept {
    if (state() != CueState::Ready) {
      return std::nullopt;
    }
    return latency_;
  }

  [[nodiscard]] const espnow::MacAddress& target() const noexcept {
    return preparation_.target();
  }

  [[nodiscard]] protocol::Prepare prepare() const noexcept {
    return {key_, entries_[current_].update};
  }

  [[nodiscard]] bool Begin(
    espnow::MacAddress target, const light::Update& update
  ) noexcept {
    const CueEntry entry{target, update};
    return Begin(std::span{&entry, 1});
  }

  // Validate the entire cue before replacing a pending GO or consuming an ID.
  [[nodiscard]] bool Begin(std::span<const CueEntry> entries) noexcept {
    if (state() == CueState::Preparing || !has_session_capacity() ||
        entries.empty() || entries.size() > entries_.size()) {
      return false;
    }
    for (std::size_t i{}; i < entries.size(); ++i) {
      const auto& entry{entries[i]};
      if (!espnow::IsUnicast(entry.address) ||
          !light::IsValidMask(entry.update.mask())) {
        return false;
      }
      const auto previous{entries.first(i)};
      if (std::ranges::find(previous, entry.address, &CueEntry::address) !=
          previous.end()) {
        return false;
      }
    }

    std::ranges::copy(entries, entries_.begin());
    ++key_.cue_id;
    progress_ = {.total = entries.size()};
    attempts_ = 0;
    StartEntry(0);
    return true;
  }

  [[nodiscard]] bool TryStartAttempt(timing::LocalTime now) noexcept {
    if (state() != CueState::Preparing) {
      return false;
    }
    if (!preparation_.TryStartAttempt(now)) {
      if (preparation_.state() != PreparationState::Unconfirmed) {
        return false;
      }
      ++progress_.unconfirmed;
      // Use this poll to start the next receiver after exhausting retries.
      if (!Advance() || !preparation_.TryStartAttempt(now)) {
        return false;
      }
    }
    if (attempts_ == 0) {
      first_attempt_ = now;
    }
    ++attempts_;
    return true;
  }

  void Sent(protocol::PacketId id, timing::LocalTime now) noexcept {
    preparation_.Sent(id, now);
  }

  void HandleReply(const Reply& reply) noexcept {
    if (state() != CueState::Preparing) {
      return;
    }
    preparation_.HandleReply(reply);
    if (preparation_.state() == PreparationState::Ready) {
      ++progress_.ready;
      if (!Advance()) {
        latency_ = reply.received_at - first_attempt_;
      }
    }
  }

  void Fail() noexcept { preparation_.Fail(); }

  void Cancel() noexcept {
    preparation_ = {};
    progress_ = {};
    attempts_ = 0;
  }

  // Consume before transmission. An ambiguous send must never rearm a GO.
  [[nodiscard]] bool TakeGo(protocol::CueKey key) noexcept {
    if (key != key_ || state() == CueState::Idle ||
        state() == CueState::Failed) {
      return false;
    }
    Cancel();
    return true;
  }

 private:
  void StartEntry(std::size_t index) noexcept {
    current_ = index;
    preparation_ = Preparation{entries_[index].address};
  }

  bool Advance() noexcept {
    if (current_ + 1 == progress_.total) {
      return false;
    }
    StartEntry(current_ + 1);
    return true;
  }

  protocol::CueKey key_;
  std::array<CueEntry, kMaxCueEntries> entries_{};
  std::size_t current_{};
  Preparation preparation_;
  CueProgress progress_;
  unsigned attempts_{};
  timing::LocalTime first_attempt_{};
  timing::Duration latency_{};
};

}  // namespace controller
