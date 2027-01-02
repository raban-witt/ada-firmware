#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

#include <unity.h>

#include "boundary_update.hpp"
#include "control/instruction.hpp"
#include "control/timeline.hpp"
#include "controller/cue.hpp"
#include "controller/preparation.hpp"
#include "espnow/types.hpp"
#include "test_updates.hpp"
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

constexpr auto kUpdate{updates::kFade};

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
  TEST_ASSERT_TRUE(update == updates::kFade);
  TEST_ASSERT_TRUE(update.mask() == light::Parameter::All);
  const auto* red{
    std::get_if<control::Timeline>(&update.instruction(light::Parameter::Red))
  };
  TEST_ASSERT_TRUE(red && red->count == 1);
  const auto& action{red->actions.front()};
  TEST_ASSERT_EQUAL_UINT32(0, action.start);
  TEST_ASSERT_TRUE(action.from == 256);
  TEST_ASSERT_TRUE(action.to == 0);
  TEST_ASSERT_TRUE(action.duration == 500'000);
  TEST_ASSERT_TRUE(action.easing == animation::Easing::Linear);
}

void TestNewExecutionNewKey() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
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
  for (auto error :
       {CommandId::ResponseConflict,
        CommandId::ResponseUnsupported,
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
constexpr auto kOff{updates::kOff};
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
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_TRUE(cue.target() == kOther);
  TEST_ASSERT_TRUE(cue.prepare().key == key);
  TEST_ASSERT_TRUE(cue.prepare().update == kOff);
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

void TestMissingFirstReceiverDoesNotBlockSecond() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  TEST_ASSERT_TRUE(cue.target() == kOther);
  cue.Sent(2, kStart);
  cue.HandleReply({kOther, 2, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kBefore));

  auto now{kDeadline};
  for (protocol::PacketId id{3}; id <= 4; ++id) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(now));
    TEST_ASSERT_TRUE(cue.target() == kPeer);
    TEST_ASSERT_TRUE(cue.prepare().update == kUpdate);
    cue.Sent(id, now);
    now += Preparation::kAckTimeout;
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(now));
  TEST_ASSERT_FALSE(cue.TryStartAttempt(now));
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(Preparation::kMaxAttempts + 1, cue.attempts());
  TEST_ASSERT_FALSE(cue.latency().has_value());
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
}

void TestFirstPassBeforeOverdueRetry() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_TRUE(cue.target() == kOther);
  cue.Sent(2, kDeadline);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_TRUE(cue.target() == kPeer);
  cue.Sent(3, kDeadline);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kBefore});
  cue.HandleReply({kPeer, 2, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().ready);
  cue.HandleReply({kOther, 2, CommandId::ResponseOk, kDeadline});
  cue.HandleReply({kPeer, 3, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
}

void TestOutOfOrderRepliesCountOnce() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(2, kStart);
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kBefore));
  cue.HandleReply({kOther, 2, CommandId::ResponseOk, kBefore});
  cue.HandleReply({kOther, 2, CommandId::ResponseOk, kBefore});
  cue.HandleReply({kOther, 2, CommandId::ResponseConflict, kBefore});
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kStart});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_TRUE(cue.latency() == kBefore - kStart);
  TEST_ASSERT_EQUAL_UINT32(2, cue.progress().ready);
}

void TestIndependentDeadlines() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  constexpr timing::Duration offset{5000};
  auto now{kStart};
  protocol::PacketId id{};
  for (unsigned round{}; round < Preparation::kMaxAttempts; ++round) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(now));
    TEST_ASSERT_TRUE(cue.target() == kPeer);
    cue.Sent(++id, now);
    if (round != 0) {
      TEST_ASSERT_FALSE(cue.TryStartAttempt(now));
    }
    TEST_ASSERT_TRUE(cue.TryStartAttempt(now + offset));
    TEST_ASSERT_TRUE(cue.target() == kOther);
    cue.Sent(++id, now + offset);
    now += Preparation::kAckTimeout;
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(now));
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().unconfirmed);
  cue.HandleReply({kOther, id, CommandId::ResponseOk, now});
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);
  TEST_ASSERT_FALSE(cue.latency().has_value());
}

void TestEarlyGoCancelsAllPendingAcks() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(2, kStart);
  TEST_ASSERT_TRUE(cue.TakeGo(cue.key()));
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kDeadline));
  cue.Sent(3, kDeadline);
  cue.HandleReply({kOther, 2, CommandId::ResponseConflict, kBefore});
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().ready);
  cue.HandleReply({kPeer, 3, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
}

void TestNegativeAckFromEarlierTargetStopsCue() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(2, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseConflict, kBefore});
  cue.HandleReply({kOther, 2, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Failed);
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().ready);
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_FALSE(cue.TakeGo(cue.key()));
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
  for (unsigned round{}; round < Preparation::kMaxAttempts; ++round) {
    for (const auto& entry : kPair) {
      // A retryable local error (no Sent) must not starve the next entry.
      TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
      TEST_ASSERT_TRUE(cue.target() == entry.address);
    }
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

  // Replace a partially confirmed cue.
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_FALSE(cue.TakeGo({17, 1}));
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(0, cue.attempts());

  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(2, kStart);
  TEST_ASSERT_TRUE(cue.TakeGo({17, 2}));
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kDeadline));
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().total);

  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.target() == kPeer);
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(3, cue.prepare().key.cue_id);
}

void TestInvalidReplacementPreservesPreparingCue() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kStart});
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(2, kStart);

  const auto key{cue.key()};

  // Duplicate target makes the replacement invalid.
  auto invalid{kPair};
  invalid[1].address = kPeer;
  TEST_ASSERT_FALSE(cue.Begin(invalid));

  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  TEST_ASSERT_TRUE(cue.key() == key);
  TEST_ASSERT_EQUAL_UINT32(2, cue.attempts());
  TEST_ASSERT_EQUAL_UINT32(2, cue.progress().total);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().ready);

  // The outstanding ACK must still complete the original cue.
  cue.HandleReply({kOther, 2, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_TRUE(cue.TakeGo(key));
}

void TestReplacementIgnoresLateAck() {
  auto& cue{NewCue(17)};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kUpdate));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(1, kStart);

  // Replace the cue while its ACK is still pending.
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kOff));
  TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
  cue.Sent(2, kStart);

  // Ignore the ACK belonging to the previous cue.
  cue.HandleReply({kPeer, 1, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().ready);

  // Only the current packet may complete the replacement.
  cue.HandleReply({kPeer, 2, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_TRUE(cue.TakeGo({17, 2}));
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
  entries[1] = {kOther, updates::kPrepareTooLarge};
  TEST_ASSERT_FALSE(cue.Begin(entries));
  entries[1] = {kOther, {}};
  TEST_ASSERT_FALSE(cue.Begin(entries));
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_EQUAL_UINT32(1, cue.progress().total);
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
  TEST_ASSERT_TRUE(cue.Begin(kPair));
  TEST_ASSERT_EQUAL_UINT32(2, cue.prepare().key.cue_id);
}

auto FullTestEntries() {
  static std::array<CueEntry, controller::kMaxCueEntries + 1> entries{};
  for (std::size_t i{}; i < entries.size(); ++i) {
    auto address{kPeer};
    address.back() = static_cast<std::uint8_t>(i);
    entries[i] = {address, kUpdate};
  }
  return std::span{entries};
}

void TestFullCueAndCapacityLimit() {
  auto& cue{NewCue(17)};
  const auto entries{FullTestEntries()};
  TEST_ASSERT_FALSE(cue.Begin(entries));
  const auto full{std::span{entries}.first(controller::kMaxCueEntries)};
  TEST_ASSERT_TRUE(cue.Begin(full));
  protocol::PacketId id{};
  for (const auto& entry : full) {
    TEST_ASSERT_TRUE(cue.TryStartAttempt(kStart));
    TEST_ASSERT_TRUE(cue.target() == entry.address);
    cue.Sent(++id, kStart);
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(kBefore));
  TEST_ASSERT_EQUAL_UINT32(0, cue.progress().ready);
  while (id != 0) {
    cue.HandleReply({full[id - 1].address, id, CommandId::ResponseOk, kStart});
    --id;
  }
  TEST_ASSERT_TRUE(cue.state() == CueState::Ready);
  TEST_ASSERT_EQUAL_UINT32(full.size(), cue.progress().ready);
  TEST_ASSERT_EQUAL_UINT32(full.size(), cue.attempts());
  TEST_ASSERT_TRUE(cue.TakeGo({17, 1}));
}

void TestAllDeadlinesOverlapAtCapacity() {
  auto& cue{NewCue(17)};
  const auto full{FullTestEntries().first(controller::kMaxCueEntries)};
  TEST_ASSERT_TRUE(cue.Begin(full));
  auto now{kStart};
  protocol::PacketId id{};
  for (unsigned round{}; round < 3; ++round) {
    for (const auto& entry : full) {
      TEST_ASSERT_TRUE(cue.TryStartAttempt(now));
      TEST_ASSERT_TRUE(cue.target() == entry.address);
      cue.Sent(++id, now);
    }
    now += std::chrono::milliseconds{50};
    TEST_ASSERT_FALSE(cue.TryStartAttempt(now - timing::Duration{1}));
    TEST_ASSERT_TRUE(cue.state() == CueState::Preparing);
  }
  TEST_ASSERT_FALSE(cue.TryStartAttempt(now));
  TEST_ASSERT_TRUE(cue.state() == CueState::Unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(full.size(), cue.progress().unconfirmed);
  TEST_ASSERT_EQUAL_UINT32(3 * full.size(), cue.attempts());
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
  RUN_TEST(TestCancelKeepsKeySequence);
  RUN_TEST(TestSharedKeyAndOwnedUpdates);
  RUN_TEST(TestMissingFirstReceiverDoesNotBlockSecond);
  RUN_TEST(TestFirstPassBeforeOverdueRetry);
  RUN_TEST(TestOutOfOrderRepliesCountOnce);
  RUN_TEST(TestIndependentDeadlines);
  RUN_TEST(TestEarlyGoCancelsAllPendingAcks);
  RUN_TEST(TestNegativeAckFromEarlierTargetStopsCue);
  RUN_TEST(TestLastReceiverExhaustsRetryBudget);
  RUN_TEST(TestAllReceiversUnconfirmed);
  RUN_TEST(TestConflictBlocksPartiallyPreparedCue);
  RUN_TEST(TestEarlyGoStopsRemainingReceivers);
  RUN_TEST(TestInvalidReplacementPreservesPreparingCue);
  RUN_TEST(TestReplacementIgnoresLateAck);
  RUN_TEST(TestInvalidListPreservesReadyCue);
  RUN_TEST(TestFullCueAndCapacityLimit);
  RUN_TEST(TestAllDeadlinesOverlapAtCapacity);
  return UNITY_END();
}

}  // namespace tests
