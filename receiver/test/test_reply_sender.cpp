#include <chrono>
#include <expected>

#include <unity.h>

#include "prepare_stats.hpp"
#include "reply_sender.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using receiver::ReplyError;
using receiver::ReplyResult;
using receiver::ReplySender;
using namespace std::chrono_literals;

void TestSubmitFailureDoesNotWait() {
  ReplySender sender;
  unsigned waits{};
  const auto result{sender.Send(
    []() -> ReplyResult { return std::unexpected{ReplyError::Peer}; },
    [&](auto) -> ReplyResult { ++waits; return {}; }
  )};
  TEST_ASSERT_TRUE(result == std::unexpected{ReplyError::Peer});
  TEST_ASSERT_EQUAL_UINT32(0, waits);
}

void TestMissingCallbackBlocksOnlyFurtherSends() {
  ReplySender sender;
  unsigned sends{};
  const auto submit{[&]() -> ReplyResult { ++sends; return {}; }};
  auto timeout{0ms};
  const auto wait{[&](auto duration) -> ReplyResult {
    timeout = duration;
    return std::unexpected{ReplyError::Timeout};
  }};

  const auto first{sender.Send(submit, wait)};
  TEST_ASSERT_TRUE(first == std::unexpected{ReplyError::Timeout});
  TEST_ASSERT_TRUE(timeout == 1000ms);
  const auto blocked{sender.Send(submit, wait)};
  TEST_ASSERT_TRUE(blocked == std::unexpected{ReplyError::Send});
  TEST_ASSERT_TRUE(timeout == 0ms);
  TEST_ASSERT_EQUAL_UINT32(1, sends);

  receiver::PrepareStats stats{};
  receiver::RecordReply(stats, first, 1000ms);
  receiver::RecordReply(stats, blocked, 0ms);
  TEST_ASSERT_EQUAL_UINT32(1, stats.ack_failed);
  TEST_ASSERT_EQUAL_UINT32(1, stats.send_errors);
  TEST_ASSERT_EQUAL_UINT32(0, stats.ack_sent);
}

void TestLateSuccessCannotConfirmNextReply() {
  ReplySender sender;
  unsigned sends{};
  const auto submit{[&]() -> ReplyResult { ++sends; return {}; }};
  const auto first{sender.Send(submit, [](auto) -> ReplyResult {
    return std::unexpected{ReplyError::Timeout};
  })};
  TEST_ASSERT_FALSE(first.has_value());

  unsigned sends_at_drain{};
  const auto second{sender.Send(submit, [&](auto duration) -> ReplyResult {
    if (duration == 0ms) {
      sends_at_drain = sends;
      return {};
    }
    return std::unexpected{ReplyError::Delivery};
  })};
  TEST_ASSERT_EQUAL_UINT32(1, sends_at_drain);
  TEST_ASSERT_TRUE(second == std::unexpected{ReplyError::Delivery});

  // A normal delivery failure completed the send. No drain is needed.
  const auto third{sender.Send(submit, [](auto duration) -> ReplyResult {
    if (duration == 0ms) {
      return std::unexpected{ReplyError::Timeout};
    }
    return {};
  })};
  TEST_ASSERT_TRUE(third.has_value());
  TEST_ASSERT_EQUAL_UINT32(3, sends);
}

void TestLateFailureDoesNotRejectNextReply() {
  ReplySender sender;
  const auto submit{[]() -> ReplyResult { return {}; }};
  const auto first{sender.Send(submit, [](auto) -> ReplyResult {
    return std::unexpected{ReplyError::Timeout};
  })};
  TEST_ASSERT_FALSE(first.has_value());
  const auto next{sender.Send(submit, [](auto duration) -> ReplyResult {
    if (duration == 0ms) {
      return std::unexpected{ReplyError::Delivery};
    }
    return {};
  })};
  TEST_ASSERT_TRUE(next.has_value());
}

}  // namespace

int RunReplySenderTests() {
  UNITY_BEGIN();
  RUN_TEST(TestSubmitFailureDoesNotWait);
  RUN_TEST(TestMissingCallbackBlocksOnlyFurtherSends);
  RUN_TEST(TestLateSuccessCannotConfirmNextReply);
  RUN_TEST(TestLateFailureDoesNotRejectNextReply);
  return UNITY_END();
}

}  // namespace tests
