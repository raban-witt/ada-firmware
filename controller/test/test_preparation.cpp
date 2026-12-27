#include <unity.h>

#include "controller/preparation.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using controller::Preparation;
using controller::PreparationState;
using protocol::CommandId;
constexpr espnow::MacAddress kPeer{2, 2, 3, 4, 5, 6};
constexpr timing::LocalTime kStart{};
constexpr auto kDeadline{kStart + Preparation::kAckTimeout};
constexpr auto kBefore{kDeadline - timing::Duration{1}};

void TestOnlyMatchingAck() {
  Preparation preparation{kPeer};
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kStart));
  preparation.Sent(7, kStart);
  preparation.HandleReply({
    {8, 2, 3, 4, 5, 6}, 7, CommandId::ResponseOk, kStart
  });
  preparation.HandleReply({kPeer, 6, CommandId::ResponseOk, kStart});
  preparation.HandleReply({kPeer, 7, CommandId::Ping, kStart});
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Preparing);
  preparation.HandleReply({kPeer, 7, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Ready);
  TEST_ASSERT_FALSE(preparation.TryStartAttempt(kDeadline));
}

void TestFailedSendDiscardsPreviousAck() {
  Preparation preparation{kPeer};
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kStart));
  preparation.Sent(7, kStart);
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kDeadline));

  preparation.HandleReply({kPeer, 7, CommandId::ResponseOk, kBefore});
  preparation.HandleReply({kPeer, 8, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kDeadline));
  preparation.Sent(9, kDeadline);
  preparation.HandleReply({kPeer, 9, CommandId::ResponseOk, kDeadline});
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Ready);
}

void TestFailedSendsExhaustBudgetWithoutWaiting() {
  Preparation preparation{kPeer};
  for (unsigned i{}; i < Preparation::kMaxAttempts; ++i) {
    TEST_ASSERT_TRUE(preparation.TryStartAttempt(kStart));
    TEST_ASSERT_EQUAL_UINT32(i + 1, preparation.attempts());
  }
  TEST_ASSERT_FALSE(preparation.TryStartAttempt(kStart));
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Unconfirmed);
  TEST_ASSERT_FALSE(preparation.latency().has_value());
  TEST_ASSERT_EQUAL_UINT32(Preparation::kMaxAttempts, preparation.attempts());
}

void TestZeroPacketIdAndAckDuringTransmission() {
  Preparation preparation{kPeer};
  const controller::Reply reply{kPeer, 0, CommandId::ResponseOk, kStart};
  preparation.HandleReply(reply);
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Preparing);
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kStart));
  preparation.Sent(0, kStart + timing::Duration{1});
  preparation.HandleReply(reply);
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Ready);
}

void TestLatencyUsesReceiveTimeDuringSend() {
  Preparation preparation{kPeer};
  const auto start{kStart + timing::Duration{100}};
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(start));
  preparation.Sent(1, start + timing::Duration{900});
  preparation.HandleReply({kPeer, 1, CommandId::ResponseOk, kStart});
  TEST_ASSERT_FALSE(preparation.latency().has_value());
  preparation.HandleReply({
    kPeer, 1, CommandId::ResponseOk, start + timing::Duration{42}
  });
  TEST_ASSERT_TRUE(preparation.latency() == timing::Duration{42});
  TEST_ASSERT_EQUAL_UINT32(1, preparation.attempts());
}

void TestLatencyIncludesTimeoutAndLocalFailure() {
  Preparation preparation{kPeer};
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kStart));
  preparation.Sent(1, kStart);
  TEST_ASSERT_FALSE(preparation.TryStartAttempt(kBefore));
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kDeadline));
  // Local send failure. No packet ID to wait for.
  const auto retry{kDeadline + timing::Duration{30}};
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(retry));
  preparation.Sent(3, kDeadline + timing::Duration{40});
  const auto ack{kDeadline + timing::Duration{60}};
  preparation.HandleReply({kPeer, 3, CommandId::ResponseOk, ack});
  TEST_ASSERT_TRUE(preparation.latency() == ack - kStart);
  TEST_ASSERT_EQUAL_UINT32(3, preparation.attempts());
}

void TestIdlePreparationIgnoresReplies() {
  Preparation preparation;
  TEST_ASSERT_FALSE(preparation.TryStartAttempt(kStart));
  preparation.HandleReply({kPeer, 0, CommandId::ResponseOk, kStart});
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Idle);
  TEST_ASSERT_EQUAL_UINT32(0, preparation.attempts());
  TEST_ASSERT_FALSE(preparation.latency().has_value());
}

void TestPreparationIsolatesReceivers() {
  constexpr espnow::MacAddress other{2, 2, 3, 4, 5, 7};
  Preparation preparation{other};
  TEST_ASSERT_TRUE(preparation.target() == other);
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kStart));
  preparation.Sent(7, kStart);
  preparation.HandleReply({kPeer, 7, CommandId::ResponseConflict, kBefore});
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Preparing);
  preparation.HandleReply({other, 7, CommandId::ResponseOk, kBefore});
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Ready);
}

void TestTerminalReplyPreservesMetrics() {
  Preparation preparation{kPeer};
  TEST_ASSERT_TRUE(preparation.TryStartAttempt(kStart));
  preparation.Sent(7, kStart);
  preparation.HandleReply({kPeer, 7, CommandId::ResponseOk, kStart});
  preparation.HandleReply({kPeer, 7, CommandId::ResponseConflict, kBefore});
  TEST_ASSERT_TRUE(preparation.state() == PreparationState::Ready);
  TEST_ASSERT_TRUE(preparation.latency() == timing::Duration::zero());
  TEST_ASSERT_EQUAL_UINT32(1, preparation.attempts());
}

}  // namespace

int RunControllerPreparationTests() {
  UNITY_BEGIN();
  RUN_TEST(TestOnlyMatchingAck);
  RUN_TEST(TestFailedSendDiscardsPreviousAck);
  RUN_TEST(TestFailedSendsExhaustBudgetWithoutWaiting);
  RUN_TEST(TestZeroPacketIdAndAckDuringTransmission);
  RUN_TEST(TestLatencyUsesReceiveTimeDuringSend);
  RUN_TEST(TestLatencyIncludesTimeoutAndLocalFailure);
  RUN_TEST(TestIdlePreparationIgnoresReplies);
  RUN_TEST(TestPreparationIsolatesReceivers);
  RUN_TEST(TestTerminalReplyPreservesMetrics);
  return UNITY_END();
}

}  // namespace tests
