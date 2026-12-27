#include "controller/application.hpp"

#include <cstddef>
#include <cstdio>
#include <string_view>

#include <driver/usb_serial_jtag.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "controller/manual.hpp"
#include "controller/radio.hpp"

namespace controller {
namespace {

constexpr char kTag[]{"Controller"};

}  // namespace

const char* Application::Status() const {
  switch (cue_.state()) {
    case CueState::Preparing: return "OK PREPARING";
    case CueState::Ready: return "OK READY";
    case CueState::Unconfirmed: return "OK UNCONFIRMED";
    case CueState::Failed: return "OK FAILED";
    case CueState::Idle: return "OK IDLE";
  }
  return "ERR STATE";
}

const char* Application::Go(std::string_view input) {
  const auto key{serial::ParseGo(input)};
  if (!key) {
    return "ERR KEY";
  }
  const auto now{timing::Now()};
  if (now < next_command_at_) {
    return "ERR COOLDOWN";
  }
  const bool ready{cue_.state() == CueState::Ready};
  if (!cue_.TakeGo(*key)) {
    return "ERR CUE";
  }
  next_command_at_ = now + manual::kCooldown;
  if (!radio_.BroadcastGo(*key)) {
    return "ERR SEND";
  }
  return ready ? "OK BROADCAST" : "OK BROADCAST UNCONFIRMED";
}

const char* Application::PrepareFade() {
  if (cue_.state() == CueState::Preparing) {
    return "ERR BUSY";
  }
  if (!radio_.HasTarget(Target::Single)) {
    return "ERR NO_TARGET";
  }
  if (!cue_.Begin(radio_.selected_peer(), manual::FadeUpdate())) {
    return "ERR SESSION";
  }
  return Status();
}

const char* Application::ExecuteManual(std::string_view input) {
  if (input == "echo") {
    return "OK ECHO";
  }
  const auto steps{manual::Steps(input)};
  if (steps.empty()) {
    return "ERR UNKNOWN";
  }
  const auto target{input == manual::kFadeAll ? Target::All : Target::Single};
  if (!radio_.HasTarget(target)) {
    return "ERR NO_TARGET";
  }
  const auto now{timing::Now()};
  if (now < next_command_at_) {
    return "ERR COOLDOWN";
  }
  next_command_at_ = now + manual::kCooldown;

  for (const auto& step : steps) {
    if (step.delay_ms != 0) {
      vTaskDelay(pdMS_TO_TICKS(step.delay_ms));
    }
    if (!radio_.Send(target, step.command)) {
      return "ERR SEND";
    }
  }
  return target == Target::All ? "OK BROADCAST" : "OK SENT";
}

void Application::Handle(serial::Request request) {
  const auto tag{request.tag.empty() ? std::string_view{"ADA"} : request.tag};
  // Six hex digits plus a space for each responding MAC suffix.
  char pong[8 + 7 * kReplyDepth]{};
  const char* result{};
  const auto input{request.command};
  if (input == "status" || input == "prepare fade") {
    result = input == "status" ? Status() : PrepareFade();
    if (cue_.state() != CueState::Idle &&
        std::string_view{result}.starts_with("OK ")) {
      const auto key{cue_.prepare().key};
      std::snprintf(
        pong, sizeof(pong), "%s %08X %08X", result,
        static_cast<unsigned>(key.session_id),
        static_cast<unsigned>(key.cue_id)
      );
      result = pong;
    }
  } else if (input.starts_with("go ")) {
    result = Go(input);
  } else if (cue_.state() == CueState::Preparing && input != "echo") {
    result = "ERR BUSY";
  } else if (input == "ping" || input == "ping all") {
    cue_.Cancel();
    const bool all{request.command == "ping all"};
    const auto peers{radio_.Discover(all ? Target::All : Target::Single)};
    if (peers) {
      auto pos{
        std::snprintf(pong, sizeof(pong), "%s", all ? "OK ALL" : "OK PONG")
      };
      for (std::size_t i{}; i < peers->count; ++i) {
        pos += std::snprintf(
          pong + pos, sizeof(pong) - pos, " %06X",
          static_cast<unsigned>(peers->suffixes[i])
        );
      }
      result = pong;
    } else {
      result = "ERR DISCOVERY";
    }
  } else {
    result = ExecuteManual(input);
  }
  char reply[sizeof(pong) + 12]{};
  const int size{std::snprintf(
    reply, sizeof(reply), "%.*s %s\r\n", static_cast<int>(tag.size()),
    tag.data(), result
  )};
  if (size <= 0 || size >= static_cast<int>(sizeof(reply)) ||
      usb_serial_jtag_write_bytes(reply, size, pdMS_TO_TICKS(500)) != size) {
    ESP_LOGE(kTag, "USB reply failed");
  }
}

void Application::PollCue() {
  // Process queued ACKs by reception time before expiring the attempt.
  Reply reply{};
  for (std::size_t i{}; i < kReplyDepth && radio_.Receive(reply); ++i) {
    cue_.HandleReply(reply);
  }

  if (!cue_.PollPrepare(timing::Now())) {
    return;
  }

  const auto result{radio_.Send(cue_.prepare())};
  if (result) {
    cue_.Sent(*result, timing::Now());
  } else if (result.error() == SendError::Retryable) {
    cue_.SendFailed();
  } else {
    cue_.Fail();
  }
}

void Application::Run() {
  serial::Reader reader;
  while (true) {
    // USB wakes us immediately. Only poll while a unicast is outstanding.
    const bool pending{cue_.state() == CueState::Preparing};
    if (pending) {
      PollCue();
    }
    char c{};
    const auto count{
      usb_serial_jtag_read_bytes(&c, 1, pending ? 1 : portMAX_DELAY)
    };
    if (count == 0 && pending) {
      continue;
    }
    if (count != 1) {
      ESP_LOGE(kTag, "USB read failed. Reset S3.");
      return;
    }
    if (const auto request{reader.Push(c)}) {
      Handle(*request);
    }
  }
}

}  // namespace controller
