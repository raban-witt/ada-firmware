#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string_view>

#include "controller/cue.hpp"
#include "controller/manual.hpp"
#include "controller/radio.hpp"
#include "controller/serial.hpp"
#include "protocol/light_command.hpp"
#include "timing/time.hpp"

namespace controller {

template <typename Policy>
class Application {
 public:
  explicit Application(protocol::SessionId session_id) noexcept
      : cue_{session_id} {}

  void Run() {
    serial::Reader reader;
    while (true) {
      // USB wakes us immediately. Only poll while a unicast is outstanding.
      const bool pending{cue_.state() == CueState::Preparing};
      if (pending) {
        PollCue();
      }
      char c{};
      const auto count{Serial::Read(c, pending)};
      if (count == 0 && pending) {
        continue;
      }
      if (count != 1) {
        return;
      }
      if (const auto request{reader.Push(c)}) {
        Handle(*request);
      }
    }
  }

 private:
  using Radio = typename Policy::Radio;
  using Serial = typename Policy::Serial;

  const char* Status() const {
    switch (cue_.state()) {
      case CueState::Preparing:
        return "OK PREPARING";
      case CueState::Ready:
        return "OK READY";
      case CueState::Unconfirmed:
        return "OK UNCONFIRMED";
      case CueState::Failed:
        return "OK FAILED";
      case CueState::Idle:
        return "OK IDLE";
    }
    return "ERR STATE";
  }

  const char* Go(std::string_view input) {
    const auto key{serial::ParseGo(input)};
    if (!key) {
      return "ERR KEY";
    }
    const auto now{Policy::Now()};
    if (now < next_command_at_) {
      return "ERR COOLDOWN";
    }
    if (cue_.state() == CueState::Preparing) {
      // A reply may have arrived while reading the end of the GO line.
      ProcessReplies();
    }
    const bool ready{cue_.state() == CueState::Ready};
    if (!cue_.TakeGo(*key)) {
      return "ERR CUE";
    }
    next_command_at_ = now + manual::kCooldown;
    const auto result{Radio::BroadcastGo(*key)};
    if (!result) {
      return result.error() == SendError::Fault ? "ERR RADIO_FAULT"
                                                : "ERR SEND";
    }
    return ready ? "OK BROADCAST" : "OK BROADCAST UNCONFIRMED";
  }

  const char* PrepareFade() {
    if (cue_.state() == CueState::Preparing) {
      return "ERR BUSY";
    }
    if (!Radio::HasTarget(Target::Single)) {
      return "ERR NO_TARGET";
    }
    constexpr auto kUpdate{protocol::ToUpdate(manual::kFade)};
    if (!cue_.Begin(Radio::selected_peer(), kUpdate)) {
      return "ERR SESSION";
    }
    return Status();
  }

  const char* ExecuteManual(std::string_view input) {
    if (input == "echo") {
      return "OK ECHO";
    }
    const auto steps{manual::Steps(input)};
    if (steps.empty()) {
      return "ERR UNKNOWN";
    }
    const auto target{input == manual::kFadeAll ? Target::All : Target::Single};
    if (!Radio::HasTarget(target)) {
      return "ERR NO_TARGET";
    }
    const auto now{Policy::Now()};
    if (now < next_command_at_) {
      return "ERR COOLDOWN";
    }
    next_command_at_ = now + manual::kCooldown;

    for (const auto& step : steps) {
      if (step.delay_ms != 0) {
        Policy::DelayMs(step.delay_ms);
      }
      if (!Radio::Send(target, step.command)) {
        return "ERR SEND";
      }
    }
    return target == Target::All ? "OK BROADCAST" : "OK SENT";
  }

  void Handle(serial::Request request) {
    const auto tag{request.tag.empty() ? std::string_view{"ADA"} : request.tag};
    // Six hex digits plus a space for each responding MAC suffix.
    constexpr auto kDiscoverySize{8 + 7 * kReplyDepth};
    constexpr auto kStatusSize{
      sizeof("OK UNCONFIRMED 00000000 00000000 9223372036854775807 4294967295")
    };
    char response[std::max(kDiscoverySize, kStatusSize)]{};
    const char* result{};
    const auto input{request.command};
    if (input == "status" || input == "prepare fade") {
      result = input == "status" ? Status() : PrepareFade();
      if (cue_.state() != CueState::Idle &&
          std::string_view{result}.starts_with("OK ")) {
        const auto key{cue_.prepare().key};
        const auto size{std::snprintf(
          response,
          sizeof(response),
          "%s %08X %08X",
          result,
          static_cast<unsigned>(key.session_id),
          static_cast<unsigned>(key.cue_id)
        )};
        if (size < 0 || static_cast<std::size_t>(size) >= sizeof(response)) {
          return;
        }
        if (const auto latency{cue_.latency()}) {
          std::snprintf(
            response + size,
            sizeof(response) - size,
            " %lld %u",
            static_cast<long long>(latency->count()),
            cue_.attempts()
          );
        } else if (cue_.state() != CueState::Preparing) {
          std::snprintf(
            response + size,
            sizeof(response) - size,
            " - %u",
            cue_.attempts()
          );
        }
        result = response;
      }
    } else if (input.starts_with("go ")) {
      result = Go(input);
    } else if (cue_.state() == CueState::Preparing && input != "echo") {
      result = "ERR BUSY";
    } else if (input == "ping" || input == "ping all") {
      cue_.Cancel();
      const bool all{request.command == "ping all"};
      const auto peers{Radio::Discover(all ? Target::All : Target::Single)};
      if (peers) {
        auto pos{std::snprintf(
          response,
          sizeof(response),
          "%s",
          all ? "OK ALL" : "OK PONG"
        )};
        for (std::size_t i{}; i < peers->count; ++i) {
          pos += std::snprintf(
            response + pos,
            sizeof(response) - pos,
            " %06X",
            static_cast<unsigned>(peers->suffixes[i])
          );
        }
        result = response;
      } else {
        result = "ERR DISCOVERY";
      }
    } else {
      result = ExecuteManual(input);
    }
    char reply[sizeof(response) + 12]{};
    const int size{std::snprintf(
      reply,
      sizeof(reply),
      "%.*s %s\r\n",
      static_cast<int>(tag.size()),
      tag.data(),
      result
    )};
    if (size > 0 && size < static_cast<int>(sizeof(reply))) {
      Serial::Write({reply, static_cast<std::size_t>(size)});
    }
  }

  void ProcessReplies() {
    Reply reply{};
    for (std::size_t i{}; i < kReplyDepth && Radio::Receive(reply); ++i) {
      cue_.HandleReply(reply);
    }
  }

  void PollCue() {
    // Process queued ACKs by reception time before expiring the attempt.
    ProcessReplies();
    if (!cue_.TryStartAttempt(Policy::Now())) {
      return;
    }

    const auto result{Radio::Send(cue_.target(), cue_.prepare())};
    if (result) {
      cue_.Sent(*result, Policy::Now());
    } else if (result.error() == SendError::Fault) {
      cue_.Fail();
    }
  }

  Cue cue_;
  timing::LocalTime next_command_at_{};
};

}  // namespace controller
