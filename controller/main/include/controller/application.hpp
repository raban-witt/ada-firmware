#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>

#include "controller/cue.hpp"
#include "controller/direct.hpp"
#include "controller/mapping.hpp"
#include "controller/midi.hpp"
#include "controller/radio.hpp"
#include "light/update.hpp"
#include "protocol/header.hpp"

namespace controller {

template <typename Policy>
class Application {
 public:
  explicit Application(protocol::SessionId session_id) noexcept
      : cue_{session_id} {}

  [[noreturn]] void Run() {
    while (true) {
      Policy::Midi::Wait(Process());
    }
  }

  [[nodiscard]] midi::WaitMode Process() {
    std::size_t count{};

    while (count < kMaxMidiPacketsPerCycle) {
      const auto packet{Policy::Midi::Read()};
      if (!packet) {
        break;
      }

      ++count;

      const auto message{midi::Decode(*packet)};
      if (!message) {
        continue;
      }

      std::visit([this](const auto& value) { HandleMessage(value); }, *message);
    }

    FlushBrightness();

    const auto mode{PollCue()};

    // More packets may be pending without another MIDI notification.
    return count == kMaxMidiPacketsPerCycle ? midi::WaitMode::NonBlocking
                                            : mode;
  }

 private:
  // Keep Prepare progressing even under continuous MIDI input.
  static constexpr std::size_t kMaxMidiPacketsPerCycle{32};

  void HandleMessage(const midi::NoteOn& message) {
    switch (message.channel) {
      case kCueChannelIndex:
        Execute(message.note);
        break;

      case kPrepareChannelIndex:
        Prepare(message.note);
        break;
    }
  }

  void HandleMessage(const midi::PitchBend& message) {
    if (mic_sync_ && message.channel == kSignalChannelIndex) {
      pitch_bend_ = message.value;
    }
  }

  void Execute(std::uint8_t note) {
    const auto update{PresetFor(note)};
    if (!update) {
      return;
    }

    ProcessReplies();
    pitch_bend_.reset();

    bool sent{};

    if (prepared_note_ == note && cue_.state() == CueState::Ready) {
      const auto key{cue_.key()};

      // Never fall back to Direct after attempting GO.
      if (cue_.TakeGo(key)) {
        sent = Policy::Radio::BroadcastGo(key).has_value();
      }
    } else {
      cue_.Cancel();
      sent = SendDirect(*update);
    }

    mic_sync_ = sent && note == kMicSyncNote;
  }

  void Prepare(std::uint8_t note) {
    const auto state{cue_.state()};

    if (prepared_note_ == note &&
        (state == CueState::Preparing || state == CueState::Ready)) {
      return;
    }

    const auto update{PresetFor(note)};
    if (!update) {
      return;
    }

    if (cue_.Begin(kAthom, *update)) {
      prepared_note_ = note;
    }
  }

  [[nodiscard]] bool SendDirect(const light::Update& update) {
    const Direct command{
      .address = kAthom,
      .group_id = protocol::kNoGroup,
      .update = update
    };

    const auto send_result{Policy::Radio::Send(command)};

    // A Prepare ACK may have arrived during the synchronous Direct send.
    ProcessReplies();

    if (!send_result && send_result.error() == SendError::Fault) {
      cue_.Fail();
    }

    return send_result.has_value();
  }

  void FlushBrightness() {
    if (!pitch_bend_) {
      return;
    }

    // Send only the latest brightness value received in this cycle.
    (void)SendDirect(BrightnessUpdate(*pitch_bend_));
    pitch_bend_.reset();
  }

  void ProcessReplies() {
    if (cue_.state() != CueState::Preparing) {
      return;
    }

    Reply reply{};

    for (std::size_t i{}; i < kReplyDepth; ++i) {
      if (!Policy::Radio::Receive(reply)) {
        break;
      }

      cue_.HandleReply(reply);
    }
  }

  [[nodiscard]] midi::WaitMode PollCue() {
    // Process queued ACKs before checking deadlines and scheduling retries.
    ProcessReplies();

    if (!cue_.TryStartAttempt(Policy::Now())) {
      return cue_.state() == CueState::Preparing ? midi::WaitMode::OneTick
                                                 : midi::WaitMode::Blocking;
    }

    const auto result{Policy::Radio::Send(cue_.target(), cue_.prepare())};

    if (result) {
      cue_.Sent(*result, Policy::Now());
    } else if (result.error() == SendError::Fault) {
      cue_.Fail();
      return midi::WaitMode::Blocking;
    }

    // Give MIDI input a turn before the next Prepare attempt.
    return midi::WaitMode::NonBlocking;
  }

  Cue cue_;

  // Relevant only while the cue is Preparing or Ready.
  std::uint8_t prepared_note_{};

  bool mic_sync_{};
  std::optional<std::uint16_t> pitch_bend_;
};

}  // namespace controller
