#include <array>
#include <expected>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include <unity.h>

#include "controller/application.hpp"
#include "controller/radio.hpp"
#include "espnow/types.hpp"
#include "protocol/light_command.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using controller::Radio;
using controller::Reply;
using controller::SendError;
using controller::Target;
using protocol::CommandId;

constexpr espnow::MacAddress kPeer{1, 2, 3, 4, 5, 6};
constexpr protocol::CueKey kKey{17, 1};

// Each test gets its own static transport and Radio specialization.
template <typename Scenario>
struct FakeTransport {
  inline static esp_err_t init_result{ESP_OK};
  inline static unsigned starts{};
  inline static unsigned sends{};
  inline static bool overflow{};
  inline static std::optional<Reply> reply;
  inline static std::optional<SendError> next_error;
  inline static std::optional<SendError> second_go_error;
  inline static std::optional<CommandId> deferred_status;
  inline static std::optional<Reply> deferred_reply;
  inline static std::array<protocol::PacketId, 2> go_ids{};
  inline static unsigned broadcasts{};

  static esp_err_t Init() {
    ++starts;
    return init_result;
  }

  static bool AddPeer(const espnow::MacAddress& address) {
    return address == kPeer;
  }

  static bool RemovePeer(const espnow::MacAddress& address) {
    return address == kPeer;
  }

  static void ClearOverflow() {
    overflow = false;
  }

  static bool Overflowed() {
    return overflow;
  }

  static void WaitForReplies() {}

  static bool Receive(Reply& result) {
    if (!reply) {
      return false;
    }
    result = *reply;
    reply.reset();
    return true;
  }

  static std::expected<void, SendError> Send(
    const espnow::MacAddress& address, espnow::PayloadView data
  ) {
    ++sends;
    const auto header{
      protocol::DecodeHeader(data.first<protocol::kHeaderLength>())
    };
    if (!header || header->group_id != protocol::kNoGroup) {
      return std::unexpected{SendError::Fault};
    }
    const auto payload{data.subspan(protocol::kHeaderLength)};
    switch (header->command_id) {
      case CommandId::Ping:
        if (address != espnow::kBroadcastMac || !payload.empty()) {
          return std::unexpected{SendError::Fault};
        }
        break;
      case CommandId::Prepare: {
        const auto prepare{protocol::Prepare::Decode(payload)};
        if (address != kPeer || !prepare || prepare->key != kKey ||
            prepare->update != protocol::ToUpdate(controller::manual::kFade)) {
          return std::unexpected{SendError::Fault};
        }
        break;
      }
      case CommandId::Go: {
        const auto go{protocol::Go::Decode(payload)};
        if (address != espnow::kBroadcastMac || !go || go->key != kKey ||
            broadcasts == go_ids.size()) {
          return std::unexpected{SendError::Fault};
        }
        go_ids[broadcasts++] = header->packet_id;
        if (broadcasts == 2) {
          next_error = second_go_error;
        }
        break;
      }
      default:
        return std::unexpected{SendError::Fault};
    }
    if (const auto error{std::exchange(next_error, std::nullopt)}) {
      return std::unexpected{*error};
    }
    if (header->command_id == CommandId::Prepare && deferred_status) {
      deferred_reply = Reply{kPeer, header->packet_id, *deferred_status, {}};
    } else if (header->command_id != CommandId::Go) {
      reply = Reply{kPeer, header->packet_id, CommandId::ResponseOk, {}};
    }
    return {};
  }
};

struct InvalidTransport : FakeTransport<InvalidTransport> {
  static bool Send(const espnow::MacAddress&, espnow::PayloadView);
};

static_assert(controller::RadioTransport<FakeTransport<struct ValidTransport>>);
static_assert(!controller::RadioTransport<InvalidTransport>);

void TestRadioRequiresInitialization() {
  using Transport = FakeTransport<struct Startup>;
  using Link = Radio<Transport>;
  static_assert(!std::is_constructible_v<Link>);
  TEST_ASSERT_FALSE(Link::Discover(Target::Single).has_value());
  TEST_ASSERT_FALSE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(0, Transport::sends);
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_FALSE(Link::HasTarget(Target::Single));
  TEST_ASSERT_FALSE(Link::HasTarget(Target::All));
  TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, Link::Init());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::starts);
}

void TestRadioFailureConsumesAttempt() {
  using Transport = FakeTransport<struct Failure>;
  using Link = Radio<Transport>;
  Transport::init_result = ESP_ERR_NO_MEM;
  TEST_ASSERT_EQUAL_INT(ESP_ERR_NO_MEM, Link::Init());
  TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, Link::Init());
  TEST_ASSERT_FALSE(Link::Discover(Target::Single).has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::starts);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::sends);
}

void TestDiscoveryReplacesSelection() {
  using Link = Radio<FakeTransport<struct Discovery>>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  TEST_ASSERT_TRUE(Link::selected_peer() == kPeer);
  TEST_ASSERT_TRUE(Link::Discover(Target::All).has_value());
  TEST_ASSERT_FALSE(Link::HasTarget(Target::Single));
  TEST_ASSERT_TRUE(Link::HasTarget(Target::All));
  TEST_ASSERT_FALSE(Link::BroadcastGo(kKey).has_value());
}

void TestGoSurvivesFirstSendFailure() {
  using Transport = FakeTransport<struct Retry>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  Transport::next_error = SendError::Retryable;
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(2, Transport::broadcasts);
  TEST_ASSERT_TRUE(Transport::go_ids[0] != Transport::go_ids[1]);
}

void TestRadioFaultStopsFurtherSends() {
  using Transport = FakeTransport<struct Fault>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  Transport::next_error = SendError::Fault;
  TEST_ASSERT_FALSE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::broadcasts);
  TEST_ASSERT_FALSE(Link::Discover(Target::Single).has_value());
  TEST_ASSERT_EQUAL_UINT32(2, Transport::sends);
}

void TestGoSurvivesSecondSendFailure() {
  using Transport = FakeTransport<struct SecondRetry>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  Transport::second_go_error = SendError::Retryable;
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(2, Transport::broadcasts);
  TEST_ASSERT_TRUE(Link::HasTarget(Target::Single));
}

void TestSecondGoFaultOverridesSuccess() {
  using Transport = FakeTransport<struct SecondFault>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  Transport::second_go_error = SendError::Fault;
  const auto result{Link::BroadcastGo(kKey)};
  TEST_ASSERT_TRUE(!result && result.error() == SendError::Fault);
  TEST_ASSERT_EQUAL_UINT32(2, Transport::broadcasts);
  TEST_ASSERT_FALSE(Link::HasTarget(Target::Single));
}

template <typename Scenario>
struct TestPolicy {
  using Transport = FakeTransport<Scenario>;
  using Radio = controller::Radio<Transport>;
  using Serial = TestPolicy;

  inline static timing::LocalTime now{};
  inline static std::string_view input;
  inline static std::string_view expected;

  static timing::LocalTime Now() {
    return now;
  }

  static void DelayMs(std::uint32_t) {}

  static int Read(char& c, bool) {
    if (input.empty()) {
      return -1;
    }
    c = input.front();
    input.remove_prefix(1);
    // Deliver the Prepare reply during the final read of the GO line.
    if (c == '\n' && Transport::deferred_reply) {
      Transport::reply = std::exchange(Transport::deferred_reply, std::nullopt);
    }
    return 1;
  }

  static void Write(std::string_view reply) {
    TEST_ASSERT_TRUE(expected.starts_with(reply));
    expected.remove_prefix(reply.size());
    if (reply == "ADA ERR RADIO_FAULT\r\n") {
      now += controller::manual::kCooldown;
    }
  }

  static void Run(std::string_view commands, std::string_view responses) {
    input = commands;
    expected = responses;
    TEST_ASSERT_EQUAL_INT(ESP_OK, Radio::Init());
    controller::Application<TestPolicy> application{kKey.session_id};
    application.Run();
    TEST_ASSERT_TRUE(expected.empty());
    TEST_ASSERT_TRUE(input.empty());
  }
};

void TestApplicationPreparesAndBroadcastsGo() {
  using Policy = TestPolicy<struct Confirmed>;
  Policy::Run(
    "ping\nprepare fade\nstatus\ngo 00000011 00000001\nstatus\n",
    "ADA OK PONG 040506\r\n"
    "ADA OK PREPARING 00000011 00000001\r\n"
    "ADA OK READY 00000011 00000001 0 1\r\n"
    "ADA OK BROADCAST\r\n"
    "ADA OK IDLE\r\n"
  );
  TEST_ASSERT_EQUAL_UINT32(2, Policy::Transport::broadcasts);
  TEST_ASSERT_EQUAL_UINT32(4, Policy::Transport::sends);
}

void TestQueuedConflictBlocksGo() {
  using Policy = TestPolicy<struct Conflict>;
  Policy::Transport::deferred_status = CommandId::ResponseConflict;
  Policy::Run(
    "ping\nprepare fade\ngo 00000011 00000001\nstatus\n",
    "ADA OK PONG 040506\r\n"
    "ADA OK PREPARING 00000011 00000001\r\n"
    "ADA ERR CUE\r\n"
    "ADA OK FAILED 00000011 00000001 - 1\r\n"
  );
  TEST_ASSERT_EQUAL_UINT32(0, Policy::Transport::broadcasts);
}

void TestQueuedAckConfirmsGo() {
  using Policy = TestPolicy<struct ConfirmAtGo>;
  Policy::Transport::deferred_status = CommandId::ResponseOk;
  Policy::Run(
    "ping\nprepare fade\ngo 00000011 00000001\n",
    "ADA OK PONG 040506\r\n"
    "ADA OK PREPARING 00000011 00000001\r\n"
    "ADA OK BROADCAST\r\n"
  );
  TEST_ASSERT_EQUAL_UINT32(2, Policy::Transport::broadcasts);
}

void TestRadioFaultConsumesGo() {
  using Policy = TestPolicy<struct FaultAtGo>;
  Policy::Transport::second_go_error = SendError::Fault;
  Policy::Run(
    "ping\nprepare fade\ngo 00000011 00000001\ngo 00000011 00000001\nstatus\n",
    "ADA OK PONG 040506\r\n"
    "ADA OK PREPARING 00000011 00000001\r\n"
    "ADA ERR RADIO_FAULT\r\n"
    "ADA ERR CUE\r\n"
    "ADA OK IDLE\r\n"
  );
  TEST_ASSERT_EQUAL_UINT32(2, Policy::Transport::broadcasts);
}

}  // namespace

int RunControllerRadioTests() {
  UNITY_BEGIN();
  RUN_TEST(TestRadioRequiresInitialization);
  RUN_TEST(TestRadioFailureConsumesAttempt);
  RUN_TEST(TestDiscoveryReplacesSelection);
  RUN_TEST(TestGoSurvivesFirstSendFailure);
  RUN_TEST(TestRadioFaultStopsFurtherSends);
  RUN_TEST(TestGoSurvivesSecondSendFailure);
  RUN_TEST(TestSecondGoFaultOverridesSuccess);
  RUN_TEST(TestApplicationPreparesAndBroadcastsGo);
  RUN_TEST(TestQueuedConflictBlocksGo);
  RUN_TEST(TestQueuedAckConfirmsGo);
  RUN_TEST(TestRadioFaultConsumesGo);
  return UNITY_END();
}

}  // namespace tests
