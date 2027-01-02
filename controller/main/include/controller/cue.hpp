#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>

#include "controller/preparation.hpp"
#include "controller/reply.hpp"
#include "espnow/addressed_prepare.hpp"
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
    return state_;
  }

  [[nodiscard]] protocol::CueKey key() const noexcept {
    return key_;
  }

  [[nodiscard]] bool has_session_capacity() const noexcept {
    return key_.session_id &&
           key_.cue_id != std::numeric_limits<protocol::CueId>::max();
  }

  [[nodiscard]] CueProgress progress() const noexcept {
    return progress_;
  }

  [[nodiscard]] unsigned attempts() const noexcept {
    return attempts_;
  }

  // First attempt of the cue to the final ACK, only for a complete success.
  [[nodiscard]] std::optional<timing::Duration> latency() const noexcept {
    if (state() != CueState::Ready) {
      return std::nullopt;
    }
    return latency_;
  }

  [[nodiscard]] const espnow::MacAddress& target() const noexcept {
    return entries_[current_].preparation.target();
  }

  [[nodiscard]] protocol::Prepare prepare() const noexcept {
    return {key_, entries_[current_].update};
  }

  [[nodiscard]] bool
  Begin(espnow::MacAddress target, const light::Update& update) noexcept {
    const CueEntry entry{target, update};
    return Begin(std::span{&entry, 1});
  }

  // Validate the entire cue before replacing a pending GO or consuming an ID.
  [[nodiscard]] bool Begin(std::span<const CueEntry> entries) noexcept {
    if (!has_session_capacity() || entries.empty() ||
        entries.size() > entries_.size()) {
      return false;
    }
    for (std::size_t i{}; i < entries.size(); ++i) {
      const auto& entry{entries[i]};
      if (!espnow::IsUnicast(entry.address) ||
          !espnow::AddressedPrepare::Fits(entry.update)) {
        return false;
      }
      const auto previous{entries.first(i)};
      if (std::ranges::find(previous, entry.address, &CueEntry::address) !=
          previous.end()) {
        return false;
      }
    }

    for (std::size_t i{}; i < entries.size(); ++i) {
      entries_[i] = {Preparation{entries[i].address}, entries[i].update};
    }
    ++key_.cue_id;
    progress_ = {.total = entries.size()};
    attempts_ = 0;
    current_ = 0;
    next_ = 0;
    latency_ = {};
    state_ = CueState::Preparing;
    return true;
  }

  // Visit every target once before retrying. Later passes skip pending ACKs.
  // Reserve at most one transmission per poll so USB can interrupt the cue.
  [[nodiscard]] bool TryStartAttempt(timing::LocalTime now) noexcept {
    if (state_ != CueState::Preparing) {
      return false;
    }
    for (std::size_t n{}; n < progress_.total; ++n) {
      const auto index{next_};
      if (++next_ == progress_.total) {
        next_ = 0;
      }
      auto& preparation{entries_[index].preparation};
      if (preparation.state() != PreparationState::Preparing) {
        continue;
      }
      if (preparation.TryStartAttempt(now)) {
        current_ = index;
        if (attempts_ == 0) {
          first_attempt_ = now;
        }
        ++attempts_;
        return true;
      }
      if (preparation.state() == PreparationState::Unconfirmed) {
        ++progress_.unconfirmed;
      }
    }
    FinishIfComplete();
    return false;
  }

  void Sent(protocol::PacketId id, timing::LocalTime now) noexcept {
    entries_[current_].preparation.Sent(id, now);
  }

  void HandleReply(const Reply& reply) noexcept {
    if (state_ != CueState::Preparing) {
      return;
    }
    for (std::size_t i{}; i < progress_.total; ++i) {
      auto& preparation{entries_[i].preparation};
      if (preparation.target() != reply.source) {
        continue;
      }
      // Begin rejects duplicate MACs. Count a terminal transition only once.
      if (preparation.state() != PreparationState::Preparing) {
        return;
      }
      preparation.HandleReply(reply);
      if (preparation.state() == PreparationState::Ready) {
        ++progress_.ready;
        latency_ = std::max(latency_, reply.received_at - first_attempt_);
        FinishIfComplete();
      } else if (preparation.state() == PreparationState::Failed) {
        Fail();
      }
      return;
    }
  }

  void Fail() noexcept {
    if (state_ == CueState::Preparing) {
      state_ = CueState::Failed;
    }
  }

  void Cancel() noexcept {
    state_ = CueState::Idle;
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
  struct Entry {
    Preparation preparation;
    light::Update update;
  };

  void FinishIfComplete() noexcept {
    if (progress_.ready + progress_.unconfirmed == progress_.total) {
      state_ = progress_.unconfirmed ? CueState::Unconfirmed : CueState::Ready;
    }
  }

  protocol::CueKey key_;
  std::array<Entry, kMaxCueEntries> entries_{};
  std::size_t current_{};
  std::size_t next_{};
  CueState state_{CueState::Idle};
  CueProgress progress_;
  unsigned attempts_{};
  timing::LocalTime first_attempt_{};
  timing::Duration latency_{};
};

}  // namespace controller
