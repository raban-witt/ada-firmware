#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "controller/cue.hpp"
#include "controller/cue_payload.hpp"
#include "controller/manual.hpp"
#include "controller/radio.hpp"
#include "controller/serial.hpp"
#include "protocol/go.hpp"
#include "timing/time.hpp"

namespace controller {

template <typename Policy>
class Application {
 public:
  explicit Application(protocol::SessionId session_id) noexcept
    : cue_{session_id} {}

  void Run() {
    std::array<std::uint8_t, 64> bytes{};
    while (true) {
      // USB wakes us immediately. Only poll while a unicast is outstanding.
      const bool pending{cue_.state() == CueState::Preparing};
      if (pending) {
        PollCue();
      }
      const auto count{Serial::Read(bytes, pending)};
      if (count < 0 || (!pending && count == 0)) {
        return;
      }
      for (int i{}; i < count; ++i) {
        if (const auto frame{reader_.Push(bytes[i])}) {
          Handle(*frame);
        }
      }
    }
  }

 private:
  using Radio = typename Policy::Radio;
  using Serial = typename Policy::Serial;
  using Command = serial::Command;
  using Status = serial::Status;

  static_assert(
    1 + kMaxCueEntries * (espnow::kMacAddressLength + protocol::kMaxLightUpdateLength)
    <= serial::kMaxPayload
  );

  // Status byte, key, attempts and optional microseconds.
  static constexpr std::size_t kKeyEnd{1 + protocol::CueKey::kLength};
  static constexpr std::size_t kAttemptsEnd{kKeyEnd + sizeof(std::uint32_t)};
  static constexpr std::size_t kReadySize{kAttemptsEnd + sizeof(std::uint64_t)};
  static constexpr auto kReplySize{std::max(
    kReadySize + 3, 1 + espnow::kMacAddressLength * kReplyDepth
  )};

  struct Response {
    std::array<std::uint8_t, kReplySize> bytes{};
    std::size_t size{1};
  };

  Status CueStatus(Response& reply) const {
    const auto state{cue_.state()};
    if (state == CueState::Idle) {
      return Status::Idle;
    }
    auto data{std::span{reply.bytes}};
    protocol::EncodeCueKey(
      data.template subspan<1, protocol::CueKey::kLength>(), cue_.key()
    );
    reply.size = kKeyEnd;
    if (state == CueState::Preparing) {
      return Status::Preparing;
    }
    protocol::WriteUint32LE(data, kKeyEnd, cue_.attempts());
    reply.size = kAttemptsEnd;
    if (const auto latency{cue_.latency()}) {
      const auto us{static_cast<std::uint64_t>(latency->count())};
      protocol::WriteUint32LE(data, kAttemptsEnd, static_cast<std::uint32_t>(us));
      protocol::WriteUint32LE(
        data, kAttemptsEnd + 4, static_cast<std::uint32_t>(us >> 32)
      );
      reply.size = kReadySize;
      return Status::Ready;
    }
    return state == CueState::Failed ? Status::Failed : Status::Unconfirmed;
  }

  Status Go(protocol::CueKey key) {
    const auto now{Policy::Now()};
    if (now < next_command_at_) {
      return Status::Cooldown;
    }
    if (cue_.state() == CueState::Preparing) {
      // A reply may have arrived while reading the end of the GO frame.
      ProcessReplies();
    }
    const bool ready{cue_.state() == CueState::Ready};
    if (!cue_.TakeGo(key)) {
      return Status::Cue;
    }
    next_command_at_ = now + manual::kCooldown;
    const auto result{Radio::BroadcastGo(key)};
    if (!result) {
      return result.error() == SendError::Fault ? Status::RadioFault : Status::Send;
    }
    return ready ? Status::Ok : Status::BroadcastUnconfirmed;
  }

  Status PrepareFade(Response& reply) {
    if (!Radio::HasTarget(Target::Single)) {
      return Status::NoTarget;
    }
    if (!cue_.Begin(Radio::selected_peer(), manual::kFade)) {
      return Status::Session;
    }
    return CueStatus(reply);
  }

  Status ExecuteManual(Command input) {
    const auto steps{manual::Steps(input)};
    if (steps.empty()) {
      return Status::Unknown;
    }
    const auto target{input == Command::FadeAll ? Target::All : Target::Single};
    if (!Radio::HasTarget(target)) {
      return Status::NoTarget;
    }
    const auto now{Policy::Now()};
    if (now < next_command_at_) {
      return Status::Cooldown;
    }
    next_command_at_ = now + manual::kCooldown;

    for (const auto& step : steps) {
      if (step.delay_ms != 0) {
        Policy::DelayMs(step.delay_ms);
      }
      if (!Radio::Send(target, step.update)) {
        return Status::Send;
      }
    }
    return Status::Ok;
  }

  Status Execute(serial::Frame frame, Response& reply) {
    const auto command{static_cast<Command>(frame.opcode)};
    if (command == Command::Go) {
      const auto go{protocol::Go::Decode(frame.payload)};
      return go ? Go(go->key) : Status::InvalidPayload;
    }
    if (!frame.payload.empty() && command != Command::Prepare) {
      return Status::InvalidPayload;
    }
    if (command == Command::Echo) {
      return Status::Ok;
    }
    if (command == Command::Status) {
      const auto status{CueStatus(reply)};
      if (status != Status::Idle) {
        const auto progress{cue_.progress()};
        reply.bytes[reply.size++] = static_cast<std::uint8_t>(progress.total);
        reply.bytes[reply.size++] = static_cast<std::uint8_t>(progress.ready);
        reply.bytes[reply.size++] = static_cast<std::uint8_t>(progress.unconfirmed);
      }
      return status;
    }
    if (cue_.state() == CueState::Preparing) {
      return Status::Busy;
    }
    if (command == Command::Prepare) {
      if (!cue_.has_session_capacity()) {
        return Status::Session;
      }
      const auto entries{DecodeCuePayload(frame.payload, staging_)};
      if (entries.empty() || !cue_.Begin(entries)) {
        return Status::InvalidPayload;
      }
      return CueStatus(reply);
    }
    if (command == Command::PrepareFade) {
      return PrepareFade(reply);
    }
    if (command == Command::Ping || command == Command::PingAll) {
      cue_.Cancel();
      const auto peers{Radio::Discover(
        command == Command::Ping ? Target::Single : Target::All
      )};
      if (!peers) {
        return Status::Discovery;
      }
      for (std::size_t i{}; i < peers->count; ++i) {
        for (auto byte : peers->addresses[i]) {
          reply.bytes[reply.size++] = byte;
        }
      }
      return Status::Ok;
    }
    return ExecuteManual(command);
  }

  void Handle(serial::Frame frame) {
    if (frame.opcode & serial::kResponseBit) {
      return;
    }
    Response reply;
    reply.bytes[0] = std::to_underlying(Execute(frame, reply));
    std::array<std::uint8_t, serial::MaxFrameSize(kReplySize)> bytes{};
    const auto opcode{
      static_cast<std::uint8_t>(frame.opcode | serial::kResponseBit)
    };
    const auto size{serial::Encode(bytes, {
      opcode, frame.id, std::span{reply.bytes}.first(reply.size)
    })};
    Serial::Write(std::span{bytes}.first(size));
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

  // Validate a replacement without touching the active cue or the task stack.
  std::array<CueEntry, kMaxCueEntries> staging_{};
  serial::Reader reader_;
  Cue cue_;
  timing::LocalTime next_command_at_{};
};

}  // namespace controller
