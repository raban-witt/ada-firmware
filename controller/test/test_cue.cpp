#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include <unity.h>

#include "controller/cue.hpp"
#include "controller/manual.hpp"
#include "controller/preparation.hpp"
#include "controller/serial.hpp"
#include "espnow/types.hpp"
#include "protocol/light_command.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using controller::Cue;
using controller::CueEntry;
using controller::CueState;
using controller::Preparation;
using protocol::CommandId;
constexpr espnow::MacAddress kPeer{2, 2, 3, 4, 5, 6};
constexpr timing::LocalTime kStart{};
constexpr auto kDeadline{kStart + Preparation::kAckTimeout};
constexpr auto kBefore{kDeadline - timing::Duration{1}};

constexpr auto kUpdate{protocol::ToUpdate(controller::manual::kFade)};

// Reuse one buffer off the target test task's stack.
Cue& NewCue(protocol::SessionId session) {
  static std::optional<Cue> cue;
  return cue.emplace(session);
}

void TestNoSessionOrEmptyUpdate() {
  auto& disabled{NewCue(0)};
  TEST_ASSERT_FALSE(disabled.Begin(kPeer, kUpdate));
  auto& cue{NewCue(17)};
  TEST_ASSERT_FALSE(cue.Begin(kPeer, {}));
  TEST_ASSERT_FALSE(cue.TakeGo({17, 1}));
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kStart));
}

void TestPreparedFadeMatchesManualCommand() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.target() == kPeer);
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
  auto& cue{NewCue(17)};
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

void TestRetryKeepsPayloadAndRejectsLateAck() {
  auto& cue{NewCue(1)};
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
  auto& cue{NewCue(1)};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  auto now{kStart};
  for (protocol::PacketId id{1}; id <= Preparation::kMaxAttempts; ++id) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(now));
    cue.Sent(id, now);
    now += Preparation::kAckTimeout;
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(now));
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_EQUAL_UINT32(Preparation::kMaxAttempts, cue.attempts());
  TEST_ASSERT_TRUE(cue.TakeGo({1, 1}));
}

void TestNegativeAckStopsRetriesAndGo() {
  for (auto error : {CommandId::ResponseConflict, CommandId::ResponseUnsupported,
                     CommandId::ResponseInvalidPayload}) {
    auto& cue{NewCue(1)};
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
  auto& cue{NewCue(1)};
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
  auto& cue{NewCue(1)};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Fail();
  TEST_ASSERT_EQUAL_UINT32(2, cue.attempts());
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_FALSE(cue.TakeGo({1, 1}));
}

void TestNewPrepareResetsMetrics() {
  auto& cue{NewCue(1)};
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

void TestCancelKeepsKeySequence() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(7, kStart);
  cue.Cancel();
  TEST_ASSERT_FALSE(cue.TakeGo({17, 1}));
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(8, kStart);
  cue.HandleReply({kPeer, 7, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  cue.HandleReply({kPeer, 8, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_TRUE(cue.TakeGo({17, 2}));
  TEST_ASSERT_FALSE(cue.TakeGo({17, 2}));
}

constexpr espnow::MacAddress kOther{2, 2, 3, 4, 5, 7};
constexpr auto kOff{protocol::ToUpdate(controller::manual::kOff)};
constexpr std::array kPair{CueEntry{kPeer, kUpdate}, CueEntry{kOther, kOff}};

void TestSharedKeyAndOwnedUpdates() {
  auto& cue{NewCue(17)};
  auto entries{kPair};
  TEST_ASSERT_TRUE(cue.Begin(entries));
  entries[1] = entries[0];
  const auto key{cue.prepare().key};
  TEST_ASSERT_EQUAL_UINT32(2, cue.progress().total);
  TEST_ASSERT_TRUE(cue.target() == kPeer);
  TEST_ASSERT_TRUE(cue.prepare().update == kUpdate);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_TRUE(cue.target() == kOther);
  TEST_ASSERT_TRUE(cue.prepare().key == key);
  TEST_ASSERT_TRUE(cue.prepare().update == kOff);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  cue.Sent(2, kDeadline);
  cue.HandleReply({kPeer, 2, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  cue.HandleReply({kOther, 2, CommandId::ResponseOk, kDeadline});
  cue.HandleReply({kOther, 2, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_EQUAL_UINT32(2, cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(2, cue.attempts());
  TEST_ASSERT_TRUE(cue.latency() == kDeadline - kStart);
  TEST_ASSERT_TRUE(cue.TakeGo(key));
  TEST_ASSERT_FALSE(cue.TakeGo(key));
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().total);
}

void TestMissingFirstReceiverContinuesInSamePoll() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  auto now{kStart};
  for (protocol::PacketId id{1}; id <= Preparation::kMaxAttempts; ++id) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(now));
    TEST_ASSERT_TRUE(cue.target() == kPeer);
    cue.Sent(id, now);
    now += Preparation::kAckTimeout;
  }
  TEST_ASSERT_TRUE(cue.TryStartAttempt(now));
  TEST_ASSERT_TRUE(cue.target() == kOther);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().unconfirmed);
  cue.Sent(4, now);
  cue.HandleReply({kPeer, 3, CommandId::ResponseOk, now});
  cue.HandleReply({kOther, 4, CommandId::ResponseOk, now});
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(Preparation::kMaxAttempts + 1, cue.attempts());
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
}

void TestLastReceiverExhaustsRetryBudget() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kStart});
  for (unsigned i{}; i < Preparation::kMaxAttempts; ++i) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
    TEST_ASSERT_TRUE(cue.target() == kOther);
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kStart));
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kStart));
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().unconfirmed);
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
}

void TestAllReceiversUnconfirmed() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  for (unsigned i{}; i < 2 * Preparation::kMaxAttempts; ++i) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kStart));
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(2, cue.progress().unconfirmed);
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
}

void TestConflictBlocksPartiallyPreparedCue() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kStart});
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(2, kStart);
  cue.HandleReply({kOther, 2, CommandId::ResponseConflict, kStart});
  TEST_ASSERT_TRUE(cue.state() == CueState::Failed);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().unconfirmed);
  TEST_ASSERT_FALSE(cue.TakeGo({17, 1}));
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
}

void TestEarlyGoStopsRemainingReceivers() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kStart});
  TEST_ASSERT_FALSE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().total);
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.target() == kPeer);
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(2, cue.prepare().key.cue_id);
}

void TestInvalidListPreservesReadyCue() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kStart});
  TEST_ASSERT_FALSE(cue.Begin(std::span<const CueEntry>{}));
  auto entries{kPair};
  entries[1].address = kPeer;
  TEST_ASSERT_FALSE(cue.Begin(entries));
  entries[1].address = espnow::kBroadcastMac;
  TEST_ASSERT_FALSE(cue.Begin(entries));
  entries[1].address = {};
  TEST_ASSERT_FALSE(cue.Begin(entries));
  entries[1] = {kOther, {}};
  TEST_ASSERT_FALSE(cue.Begin(entries));
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().total);
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_EQUAL_UINT32(2, cue.prepare().key.cue_id);
}

void TestFullCueAndCapacityLimit() {
  auto& cue{NewCue(17)};
  static std::array<CueEntry, controller::kMaxCueEntries + 1> entries{};
  for (std::size_t i{}; i < entries.size(); ++i) {
    auto address{kPeer};
    address.back() = static_cast<std::uint8_t>(i);
    entries[i] = {address, kUpdate};
  }
  TEST_ASSERT_FALSE(cue.Begin(entries));
  const auto full{std::span{entries}.first(controller::kMaxCueEntries)};
  TEST_ASSERT_TRUE(cue.Begin(full));
  protocol::PacketId id{};
  for (const auto& entry : full) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
    TEST_ASSERT_TRUE(cue.target() == entry.address);
    cue.Sent(++id, kStart);
    cue.HandleReply({entry.address, id, CommandId::ResponseOk, kStart});
  }
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_EQUAL_UINT32(full.size(), cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(full.size(), cue.attempts());
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
}

}  // namespace

int RunControllerCueTests() {
  UNITY_BEGIN();
  RUN_TEST(TestNoSessionOrEmptyUpdate);
  RUN_TEST(TestPreparedFadeMatchesManualCommand);
  RUN_TEST(TestNewExecutionNewKey);
  RUN_TEST(TestRetryKeepsPayloadAndRejectsLateAck);
  RUN_TEST(TestMissingAcksAllowManualGo);
  RUN_TEST(TestNegativeAckStopsRetriesAndGo);
  RUN_TEST(TestGoCancelsPendingRetry);
  RUN_TEST(TestSendFailureAndRadioFault);
  RUN_TEST(TestNewPrepareResetsMetrics);
  RUN_TEST(TestTaggedGoFullRange);
  RUN_TEST(TestRejectMalformedGo);
  RUN_TEST(TestCancelKeepsKeySequence);
  RUN_TEST(TestSharedKeyAndOwnedUpdates);
  RUN_TEST(TestMissingFirstReceiverContinuesInSamePoll);
  RUN_TEST(TestLastReceiverExhaustsRetryBudget);
  RUN_TEST(TestAllReceiversUnconfirmed);
  RUN_TEST(TestConflictBlocksPartiallyPreparedCue);
  RUN_TEST(TestEarlyGoStopsRemainingReceivers);
  RUN_TEST(TestInvalidListPreservesReadyCue);
  RUN_TEST(TestFullCueAndCapacityLimit);
  return UNITY_END();
}

}  // namespace tests
