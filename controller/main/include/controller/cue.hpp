#pragma once

#include <limits>
#include <optional>

#include "controller/preparation.hpp"
#include "controller/reply.hpp"
#include "espnow/types.hpp"
#include "light/update.hpp"
#include "protocol/prepare.hpp"
#include "timing/time.hpp"

namespace controller {

// For one receiver, the cue has the state of its preparation.
using CueState = PreparationState;

class Cue {
 public:
  explicit constexpr Cue(protocol::SessionId session)
    : prepare_{{session, 0}, {}} {}

  [[nodiscard]] CueState state() const noexcept {
    return preparation_.state();
  }

  [[nodiscard]] unsigned attempts() const noexcept {
    return preparation_.attempts();
  }

  [[nodiscard]] std::optional<timing::Duration> latency() const noexcept {
    return preparation_.latency();
  }

  [[nodiscard]] const espnow::MacAddress& target() const noexcept {
    return preparation_.target();
  }

  [[nodiscard]] const protocol::Prepare& prepare() const noexcept {
    return prepare_;
  }

  [[nodiscard]] bool Begin(
    espnow::MacAddress target, const light::Update& update
  ) noexcept {
    auto& key{prepare_.key};
    if (state() == CueState::Preparing || !key.session_id ||
        key.cue_id == std::numeric_limits<protocol::CueId>::max() ||
        !light::IsValidMask(update.mask())) {
      return false;
    }
    ++key.cue_id;
    prepare_.update = update;
    preparation_ = Preparation{target};
    return true;
  }

  [[nodiscard]] bool TryStartAttempt(timing::LocalTime now) noexcept {
    return preparation_.TryStartAttempt(now);
  }

  void Sent(protocol::PacketId id, timing::LocalTime now) noexcept {
    preparation_.Sent(id, now);
  }

  void HandleReply(const Reply& reply) noexcept {
    preparation_.HandleReply(reply);
  }

  void Fail() noexcept { preparation_.Fail(); }

  void Cancel() noexcept { preparation_ = {}; }

  // Consume before transmission. An ambiguous send must never rearm a GO.
  [[nodiscard]] bool TakeGo(protocol::CueKey key) noexcept {
    if (key != prepare_.key || state() == CueState::Idle ||
        state() == CueState::Failed) {
      return false;
    }
    Cancel();
    return true;
  }

 private:
  protocol::Prepare prepare_;
  Preparation preparation_;
};

}  // namespace controller
