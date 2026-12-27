#pragma once

#include <chrono>
#include <limits>
#include <optional>

#include "controller/reply.hpp"
#include "espnow/types.hpp"
#include "protocol/prepare.hpp"
#include "timing/time.hpp"

namespace controller {

enum class CueState {
  Idle,
  Preparing,
  Ready,
  Unconfirmed,
  Failed
};

class Cue {
 public:
  static constexpr unsigned kMaxAttempts{3};
  static constexpr auto kAckTimeout{std::chrono::milliseconds{50}};

  explicit constexpr Cue(protocol::SessionId session)
    : prepare_{{session, 0}, {}} {}

  [[nodiscard]] CueState state() const noexcept {
    return state_;
  }

  [[nodiscard]] unsigned attempts() const noexcept { return attempts_; }

  [[nodiscard]] std::optional<timing::Duration> latency() const noexcept {
    if (state_ != CueState::Ready) {
      return std::nullopt;
    }
    return latency_;
  }

  [[nodiscard]] const espnow::MacAddress& target() const noexcept {
    return target_;
  }

  [[nodiscard]] const protocol::Prepare& prepare() const noexcept {
    return prepare_;
  }

  [[nodiscard]] bool Begin(
    espnow::MacAddress target, const light::Update& update
  ) noexcept {
    auto& key{prepare_.key};
    if (state_ == CueState::Preparing || !key.session_id ||
        key.cue_id == std::numeric_limits<protocol::CueId>::max() ||
        !light::IsValidMask(update.mask())) {
      return false;
    }
    ++key.cue_id;
    prepare_.update = update;
    target_ = target;
    attempts_ = 0;
    pending_packet_id_.reset();
    state_ = CueState::Preparing;
    return true;
  }

  // The radio serializes sends. ACKs arriving during TX are queued.
  void Sent(protocol::PacketId id, timing::LocalTime now) noexcept {
    pending_packet_id_ = id;
    deadline_ = now + kAckTimeout;
  }

  void HandleReply(const Reply& reply) noexcept {
    if (state_ != CueState::Preparing || reply.source != target_ ||
        pending_packet_id_ != reply.packet_id ||
        reply.received_at < first_attempt_ || reply.received_at >= deadline_ ||
        !protocol::IsResponse(reply.status)) {
      return;
    }
    if (reply.status != protocol::CommandId::ResponseOk) {
      state_ = CueState::Failed;
      return;
    }
    latency_ = reply.received_at - first_attempt_;
    state_ = CueState::Ready;
  }

  // Count each send request, including immediate local failures.
  [[nodiscard]] bool TryStartAttempt(timing::LocalTime now) noexcept {
    if (state_ != CueState::Preparing || (pending_packet_id_ && now < deadline_)) {
      return false;
    }
    pending_packet_id_.reset();
    if (attempts_ >= kMaxAttempts) {
      state_ = CueState::Unconfirmed;
      return false;
    }
    if (attempts_ == 0) {
      first_attempt_ = now;
    }
    ++attempts_;
    return true;
  }

  void Fail() noexcept { state_ = CueState::Failed; }
  void Cancel() noexcept { state_ = CueState::Idle; }

  // Consume before transmission. An ambiguous send must never rearm a GO.
  [[nodiscard]] bool TakeGo(protocol::CueKey key) noexcept {
    if (key != prepare_.key || state_ == CueState::Idle ||
        state_ == CueState::Failed) {
      return false;
    }
    Cancel();
    return true;
  }

 private:
  protocol::Prepare prepare_;
  espnow::MacAddress target_{};
  CueState state_{CueState::Idle};
  unsigned attempts_{};
  std::optional<protocol::PacketId> pending_packet_id_;
  timing::LocalTime first_attempt_{};
  timing::LocalTime deadline_{};
  timing::Duration latency_{};
};

}  // namespace controller
