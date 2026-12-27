#include <unity.h>

#include "controller/cue.hpp"
#include "controller/manual.hpp"
#include "controller/serial.hpp"
#include "espnow/types.hpp"
#include "protocol/light_command.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using controller::Cue;
using controller::CueState;
using protocol::CommandId;
constexpr espnow::MacAddress kPeer{1, 2, 3, 4, 5, 6};
constexpr timing::LocalTime kStart{};
constexpr auto kDeadline{kStart + Cue::kAckTimeout};
constexpr auto kBefore{kDeadline - timing::Duration{1}};

constexpr auto kUpdate{protocol::ToUpdate(controller::manual::kFade)};

void TestNoSessionOrEmptyUpdate() {
  Cue disabled{0};
  TEST_ASSERT_FALSE(disabled.Begin(kPeer, kUpdate));
  Cue cue{17};
  TEST_ASSERT_FALSE(cue.Begin(kPeer, {}));
  TEST_ASSERT_FALSE(cue.TakeGo({17, 1}));
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kStart));
}

void TestPreparedFadeMatchesManualCommand() {
  Cue cue{17};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  const auto& update{cue.prepare().update};
  const auto& fade{controller::manual::kFade};
  TEST_ASSERT_TRUE(update.mask() == fade.mask);
  const auto& red{update.transition(light::Parameter::Red)};
  TEST_ASSERT_TRUE(red.from == fade.from.red);
  TEST_ASSERT_TRUE(red.to == fade.to.red);
  TEST_ASSERT_TRUE(red.duration == fade.duration);
  TEST_ASSERT_TRUE(red.easing == fade.easing);
}

void TestNewExecutionNewKey() {
  Cue cue{17};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_FALSE(cue.Begin(kPeer, kUpdate));
  const protocol::CueKey first{17, 1};
  TEST_ASSERT_TRUE(cue.prepare().key == first);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_FALSE(cue.TakeGo(first));
  TEST_ASSERT_TRUE(cue.TakeGo({17, 2}));
}

void TestOnlyMatchingAck() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(7, kStart);
  cue.HandleReply({{9, 2, 3, 4, 5, 6}, 7, CommandId::ResponseOk, kStart});
  cue.HandleReply({kPeer, 6, CommandId::ResponseOk, kStart});
  cue.HandleReply({kPeer, 7, CommandId::Ping, kStart});
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  cue.HandleReply({kPeer, 7, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_TRUE(cue.TakeGo({1, 1}));
  TEST_ASSERT_FALSE(cue.TakeGo({1, 1}));
}

void TestRetryKeepsPayloadAndRejectsLateAck() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  const auto original{cue.prepare()};
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(9, kStart);
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kBefore));
  cue.HandleReply({kPeer, 9, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  cue.Sent(10, kDeadline);
  TEST_ASSERT_TRUE(cue.prepare() == original);
  cue.HandleReply({kPeer, 9, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  cue.HandleReply({kPeer, 10, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
}

void TestMissingAcksAllowManualGo() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  auto now{kStart};
  for (protocol::PacketId id{1}; id <= 3; ++id) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(now));
    cue.Sent(id, now);
    now += Cue::kAckTimeout;
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(now));
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_EQUAL_UINT32(Cue::kMaxAttempts, cue.attempts());
  TEST_ASSERT_TRUE(cue.TakeGo({1, 1}));
}

void TestNegativeAckStopsRetriesAndGo() {
  for (auto error : {CommandId::ResponseConflict, CommandId::ResponseUnsupported,
                     CommandId::ResponseInvalidPayload}) {
    Cue cue{1};
    TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
    TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
    cue.Sent(1, kStart);
    cue.HandleReply({kPeer, 1, error, kStart});
    TEST_ASSERT_TRUE(cue.state() == CueState::Failed);
    TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
    TEST_ASSERT_FALSE(cue.TakeGo({1, 1}));
    TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  }
}

void TestGoCancelsPendingRetry() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  TEST_ASSERT_FALSE(cue.TakeGo({2, 1}));
  TEST_ASSERT_TRUE(cue.TakeGo({1, 1}));
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_TRUE(cue.state() == CueState::Idle);
}

void TestSendFailureAndRadioFault() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Fail();
  TEST_ASSERT_EQUAL_UINT32(2, cue.attempts());
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_FALSE(cue.TakeGo({1, 1}));
}

void TestFailedSendDiscardsPreviousAck() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(7, kStart);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));

  cue.HandleReply({kPeer, 7, CommandId::ResponseOk, kBefore});
  cue.HandleReply({kPeer, 8, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  cue.Sent(9, kDeadline);
  cue.HandleReply({kPeer, 9, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
}

void TestFailedSendsExhaustBudgetWithoutWaiting() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  for (unsigned i{}; i < Cue::kMaxAttempts; ++i) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
    TEST_ASSERT_EQUAL_UINT32(i + 1, cue.attempts());
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kStart));
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_EQUAL_UINT32(Cue::kMaxAttempts, cue.attempts());
  TEST_ASSERT_TRUE(cue.TakeGo({1, 1}));
}

void TestZeroPacketIdAndAckDuringTransmission() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  const controller::Reply reply{kPeer, 0, CommandId::ResponseOk, kStart};
  cue.HandleReply(reply);
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(0, kStart + timing::Duration{1});
  cue.HandleReply(reply);
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
}

void TestLatencyUsesReceiveTimeDuringSend() {
  Cue cue{1};
  const auto start{kStart + timing::Duration{100}};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(start));
  cue.Sent(1, start + timing::Duration{900});
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kStart});
  TEST_ASSERT_FALSE(cue.latency().has_value());
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, start + timing::Duration{42}});
  TEST_ASSERT_TRUE(cue.latency() == timing::Duration{42});
  TEST_ASSERT_EQUAL_UINT32(1, cue.attempts());
}

void TestLatencyIncludesTimeoutAndLocalFailure() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kBefore));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  // Local send failure. No packet ID to wait for.
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline + timing::Duration{30}));
  cue.Sent(3, kDeadline + timing::Duration{40});
  const auto ack{kDeadline + timing::Duration{60}};
  cue.HandleReply({kPeer, 3, CommandId::ResponseOk, ack});
  TEST_ASSERT_TRUE(cue.latency() == ack - kStart);
  TEST_ASSERT_EQUAL_UINT32(3, cue.attempts());
}

void TestNewPrepareResetsMetrics() {
  Cue cue{1};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.latency().has_value());
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_EQUAL_UINT32(0, cue.attempts());
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  cue.Sent(2, kDeadline);
  cue.HandleReply({kPeer, 2, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.latency() == timing::Duration::zero());
}

void TestTaggedGoFullRange() {
  controller::serial::Reader reader;
  for (char c : std::string_view{"@0123abcd go FFFFFFFF 80000000"}) {
    TEST_ASSERT_FALSE(reader.Push(c).has_value());
  }
  const auto request{reader.Push('\n')};
  TEST_ASSERT_TRUE(request.has_value());
  const protocol::CueKey expected{0xffffffffu, 0x80000000u};
  TEST_ASSERT_TRUE(controller::serial::ParseGo(request->command) == expected);
}

void TestRejectMalformedGo() {
  for (auto input : {"go", "go 1 1", "go 00000000 00000001", "go 00000001 00000000",
                     "go 00000001 0000001Z", "go 00000001 00000001 "}) {
    TEST_ASSERT_FALSE(controller::serial::ParseGo(input).has_value());
  }
}

}  // namespace

int RunControllerCueTests() {
  UNITY_BEGIN();
  RUN_TEST(TestNoSessionOrEmptyUpdate);
  RUN_TEST(TestPreparedFadeMatchesManualCommand);
  RUN_TEST(TestNewExecutionNewKey);
  RUN_TEST(TestOnlyMatchingAck);
  RUN_TEST(TestRetryKeepsPayloadAndRejectsLateAck);
  RUN_TEST(TestMissingAcksAllowManualGo);
  RUN_TEST(TestNegativeAckStopsRetriesAndGo);
  RUN_TEST(TestGoCancelsPendingRetry);
  RUN_TEST(TestSendFailureAndRadioFault);
  RUN_TEST(TestFailedSendDiscardsPreviousAck);
  RUN_TEST(TestFailedSendsExhaustBudgetWithoutWaiting);
  RUN_TEST(TestZeroPacketIdAndAckDuringTransmission);
  RUN_TEST(TestLatencyUsesReceiveTimeDuringSend);
  RUN_TEST(TestLatencyIncludesTimeoutAndLocalFailure);
  RUN_TEST(TestNewPrepareResetsMetrics);
  RUN_TEST(TestTaggedGoFullRange);
  RUN_TEST(TestRejectMalformedGo);
  return UNITY_END();
}

}  // namespace tests
