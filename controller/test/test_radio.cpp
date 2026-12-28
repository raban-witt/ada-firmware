#include <algorithm>
#include <array>
#include <chrono>
#include <expected>
#include <optional>
#include <initializer_list>
#include <span>
#include <type_traits>
#include <utility>

#include <unity.h>

#include "controller/application.hpp"
#include "controller/radio.hpp"
#include "espnow/addressed_prepare.hpp"
#include "espnow/types.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using controller::Radio;
using controller::Reply;
using controller::SendError;
using controller::Target;
using controller::Direct;
using protocol::CommandId;

constexpr espnow::MacAddress kPeer{2, 2, 3, 4, 5, 6};
constexpr espnow::MacAddress kOther{2, 2, 3, 4, 5, 7};
constexpr protocol::CueKey kKey{17, 1};
constexpr auto kPrepare{[] {
  protocol::Prepare prepare{.key = kKey};
  prepare.update.Set(light::Parameter::Red, {.red = 42});
  return prepare;
}()};

using espnow::AddressedPrepare;
static_assert(protocol::Command<AddressedPrepare>);
static_assert(protocol::kMaxPacketLength<AddressedPrepare> <= espnow::kMaxPayloadSize);

void TestAddressedPrepareWireFormat() {
  constexpr AddressedPrepare command{kPeer, kPrepare};
  constexpr std::array<std::uint8_t, 22> expected{
    0x34, 0x12, 0, 0x23, 2, 2, 3, 4, 5, 6,
    17, 0, 0, 0, 1, 0, 0, 0, 1, 0, 42, 0
  };
  std::array<std::uint8_t, protocol::kMaxPacketLength<AddressedPrepare>> bytes{};
  const auto size{protocol::EncodePacket(bytes, 0x1234, 0, command)};
  TEST_ASSERT_EQUAL_UINT32(expected.size(), size);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), bytes.data(), size);
  const auto payload{std::span{expected}.subspan<protocol::kHeaderLength>()};
  TEST_ASSERT_TRUE(AddressedPrepare::Decode(payload) == command);
}

void TestOnlyAddressedReceiverMayReply() {
  using espnow::kBroadcastMac;
  // A complete target with a missing body permits only that target to NACK.
  TEST_ASSERT_TRUE(AddressedPrepare::IsFor(kBroadcastMac, kPeer, kPeer));
  TEST_ASSERT_FALSE(AddressedPrepare::Decode(kPeer));
  TEST_ASSERT_FALSE(AddressedPrepare::IsFor(kBroadcastMac, kPeer, kOther));
  TEST_ASSERT_FALSE(AddressedPrepare::IsFor(kPeer, kPeer, kPeer));
  TEST_ASSERT_FALSE(AddressedPrepare::IsFor(kBroadcastMac, kBroadcastMac, kPeer));
  TEST_ASSERT_FALSE(AddressedPrepare::IsFor(kBroadcastMac, std::span{kPeer}.first(5), kPeer));
}

void TestAddressedPrepareRejectsInvalidTargets() {
  std::array<std::uint8_t, AddressedPrepare::kMaxPayloadLength> bytes{};
  const AddressedPrepare valid{kPeer, kPrepare};
  const auto size{valid.Encode(bytes)};
  TEST_ASSERT_TRUE(size > 0);
  constexpr espnow::MacAddress multicast{1, 2, 3, 4, 5, 6};
  for (const auto& target : {espnow::MacAddress{}, multicast, espnow::kBroadcastMac}) {
    const AddressedPrepare invalid{target, kPrepare};
    TEST_ASSERT_EQUAL_UINT32(0, invalid.Encode(bytes));
    std::ranges::copy(target, bytes.begin());
    TEST_ASSERT_FALSE(AddressedPrepare::Decode(std::span{bytes}.first(size)));
  }
}

void TestAddressedPrepareBounds() {
  std::array<std::uint8_t, AddressedPrepare::kMaxPayloadLength> bytes{};
  const AddressedPrepare command{kPeer, kPrepare};
  const auto size{command.Encode(bytes)};
  TEST_ASSERT_TRUE(size > 0);
  for (std::size_t n{}; n < size; ++n) {
    auto part{std::span{bytes}.first(n)};
    TEST_ASSERT_FALSE(AddressedPrepare::Decode(part));
    TEST_ASSERT_EQUAL_UINT32(0, command.Encode(part));
  }
  TEST_ASSERT_FALSE(AddressedPrepare::Decode(std::span{bytes}.first(size + 1)));
  const AddressedPrepare invalid{kPeer, {}};
  TEST_ASSERT_EQUAL_UINT32(0, invalid.Encode(bytes));
}

// Each test gets its own static transport and Radio specialization.
template <typename Scenario>
struct FakeTransport {
  inline static esp_err_t init_result{ESP_OK};
  inline static unsigned starts{};
  inline static unsigned sends{};
  inline static unsigned adds{};
  inline static unsigned removals{};
  inline static bool multi{};
  inline static std::uint8_t last_group{};
  inline static std::optional<SendError> direct_error;
  inline static bool drop_prepare{};
  inline static timing::LocalTime now{};
  inline static bool fail_add{};
  inline static bool fail_remove{};
  inline static std::optional<espnow::MacAddress> active;
  inline static espnow::MacAddress last_destination{};
  inline static bool overflow{};
  inline static std::optional<Reply> reply;
  inline static std::optional<SendError> next_error;
  inline static std::array<std::optional<SendError>, 3> go_errors{};
  inline static std::optional<CommandId> deferred_status;
  inline static std::optional<Reply> deferred_reply;
  inline static std::array<protocol::PacketId, 3> go_ids{};
  inline static unsigned broadcasts{};

  static esp_err_t Init() {
    ++starts;
    return init_result;
  }

  static bool AddPeer(const espnow::MacAddress& address) {
    ++adds;
    if (active || fail_add || (address != kPeer && address != kOther)) {
      return false;
    }
    active = address;
    return true;
  }

  static bool RemovePeer(const espnow::MacAddress& address) {
    ++removals;
    if (active != address || fail_remove) {
      return false;
    }
    active.reset();
    return true;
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
    last_destination = address;
    if (address != espnow::kBroadcastMac && active != address) {
      return std::unexpected{SendError::Fault};
    }
    const auto header{
      protocol::DecodeHeader(data.first<protocol::kHeaderLength>())
    };
    if (!header || (header->command_id != CommandId::LightUpdate &&
                    header->group_id != protocol::kNoGroup)) {
      return std::unexpected{SendError::Fault};
    }
    const auto payload{data.subspan(protocol::kHeaderLength)};
    auto source{kPeer};
    switch (header->command_id) {
      case CommandId::Ping:
        if (address != espnow::kBroadcastMac || !payload.empty()) {
          return std::unexpected{SendError::Fault};
        }
        break;
      case CommandId::AddressedPrepare: {
        const auto command{espnow::AddressedPrepare::Decode(payload)};
        if (address != espnow::kBroadcastMac || !command) {
          return std::unexpected{SendError::Fault};
        }
        source = command->target;
        auto expected{kPrepare};
        if (multi) {
          if (sends > 3 || source != (sends == 2 ? kOther : kPeer)) {
            return std::unexpected{SendError::Fault};
          }
          expected.update = {};
          if (source == kPeer) {
            expected.update.Set(light::Parameter::Red, {.red = 42});
          } else {
            expected.update.To(
              light::Parameter::Blue, {.blue = 7}, 500, animation::Easing::Linear
            );
          }
        }
        if (command->prepare != expected) {
          return std::unexpected{SendError::Fault};
        }
        break;
      }
      case CommandId::LightUpdate:
        last_group = header->group_id;
        if (deferred_reply) {
          reply = std::exchange(deferred_reply, std::nullopt);
          now += controller::Preparation::kAckTimeout;
        }
        if (direct_error) {
          return std::unexpected{*direct_error};
        }
        if (!protocol::LightUpdate::Decode(payload)) {
          return std::unexpected{SendError::Fault};
        }
        break;
      case CommandId::Go: {
        const auto go{protocol::Go::Decode(payload)};
        if (address != espnow::kBroadcastMac || !go || go->key != kKey ||
            broadcasts == go_ids.size()) {
          return std::unexpected{SendError::Fault};
        }
        go_ids[broadcasts] = header->packet_id;
        if (go_errors[broadcasts]) {
          next_error = go_errors[broadcasts];
        }
        ++broadcasts;
        break;
      }
      default:
        return std::unexpected{SendError::Fault};
    }
    if (const auto error{std::exchange(next_error, std::nullopt)}) {
      return std::unexpected{*error};
    }
    if (header->command_id == CommandId::AddressedPrepare && drop_prepare) {
      drop_prepare = false;
      return {};
    }
    if (header->command_id == CommandId::AddressedPrepare && deferred_status) {
      deferred_reply = Reply{source, header->packet_id, *deferred_status, {}};
    } else if (header->command_id == CommandId::Ping ||
               header->command_id == CommandId::AddressedPrepare) {
      reply = Reply{source, header->packet_id, CommandId::ResponseOk, now};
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
  TEST_ASSERT_FALSE(Link::Send(kPeer, kPrepare).has_value());
  TEST_ASSERT_EQUAL_UINT32(0, Transport::adds);
  TEST_ASSERT_FALSE(Link::Discover(Target::Single).has_value());
  TEST_ASSERT_FALSE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(0, Transport::sends);
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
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

void TestDiscoveryReportsAddressWithoutAddingPeer() {
  using Transport = FakeTransport<struct Discovery>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  const auto peers{Link::Discover(Target::Single)};
  TEST_ASSERT_TRUE(peers && peers->count == 1 && peers->addresses[0] == kPeer);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::adds);
}

void TestRadioSendsOnlyEncodedBytes() {
  using Transport = FakeTransport<struct Compact>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  TEST_ASSERT_FALSE(Link::Send(Direct{kPeer, 0, {}}).has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::sends);
  light::Update update;
  update.Set(light::Parameter::Red, {.red = 42});
  TEST_ASSERT_TRUE(Link::Send(Direct{kPeer, 0, update}).has_value());
  TEST_ASSERT_EQUAL_UINT32(2, Transport::sends);
}

void TestPrepareNeedsNoUnicastPeer() {
  using Transport = FakeTransport<struct Reuse>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  const auto first{Link::Send(kPeer, kPrepare)};
  const auto second{Link::Send(kPeer, kPrepare)};
  TEST_ASSERT_TRUE(first && second && *first != *second);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

void TestPrepareChangesAckSourceWithoutSwitchingPeers() {
  using Transport = FakeTransport<struct Switch>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(kPeer, kPrepare).has_value());
  const auto id{Link::Send(kOther, kPrepare)};
  TEST_ASSERT_TRUE(id.has_value());
  Reply reply{};
  TEST_ASSERT_TRUE(Link::Receive(reply));
  TEST_ASSERT_TRUE(reply.source == kOther && reply.packet_id == *id);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
}

void TestDirectAddsPeerAfterPrepare() {
  using Transport = FakeTransport<struct Manual>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  TEST_ASSERT_EQUAL_UINT32(0, Transport::adds);
  TEST_ASSERT_TRUE(Link::Send(kOther, kPrepare).has_value());
  TEST_ASSERT_TRUE(Link::Send(Direct{kPeer, 0, kPrepare.update}).has_value());
  TEST_ASSERT_TRUE(Transport::last_destination == kPeer);
  TEST_ASSERT_EQUAL_UINT32(1, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
}

void TestBroadcastsPreserveUnicastPeer() {
  using Transport = FakeTransport<struct Broadcast>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(Direct{kOther, 0, kPrepare.update}).has_value());
  TEST_ASSERT_TRUE(Link::Discover(Target::All).has_value());
  TEST_ASSERT_TRUE(Link::Send(kPeer, kPrepare).has_value());
  for (std::uint8_t group : {0, 1, 255}) {
    const Direct direct{espnow::kBroadcastMac, group, kPrepare.update};
    TEST_ASSERT_TRUE(Link::Send(direct).has_value());
    TEST_ASSERT_EQUAL_UINT32(group, Transport::last_group);
  }
  TEST_ASSERT_TRUE(Transport::last_destination == espnow::kBroadcastMac);
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_TRUE(Link::Send(Direct{kOther, 0, kPrepare.update}).has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
}

void TestInvalidPrepareTargetPreservesPeer() {
  using Transport = FakeTransport<struct InvalidAddress>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(Direct{kPeer, 0, kPrepare.update}).has_value());
  constexpr espnow::MacAddress multicast{1, 2, 3, 4, 5, 6};
  for (const auto& address : {espnow::MacAddress{}, multicast,
                              espnow::kBroadcastMac}) {
    TEST_ASSERT_FALSE(Link::Send(address, kPrepare).has_value());
  }
  TEST_ASSERT_EQUAL_UINT32(1, Transport::sends);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
  TEST_ASSERT_TRUE(Link::Send(Direct{kPeer, 0, kPrepare.update}).has_value());
}

void TestFailedAddLeavesSlotEmptyForRetry() {
  using Transport = FakeTransport<struct FailedAdd>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(Direct{kPeer, 0, kPrepare.update}).has_value());
  Transport::fail_add = true;
  const auto result{Link::Send(Direct{kOther, 0, kPrepare.update})};
  TEST_ASSERT_TRUE(!result && result.error() == SendError::Retryable);
  TEST_ASSERT_FALSE(Transport::active.has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::sends);
  Transport::fail_add = false;
  TEST_ASSERT_TRUE(Link::Send(Direct{kOther, 0, kPrepare.update}).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(1, Transport::removals);
}

void TestFailedRemovalStopsRadio() {
  using Transport = FakeTransport<struct FailedRemoval>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(Direct{kPeer, 0, kPrepare.update}).has_value());
  Transport::fail_remove = true;
  const auto result{Link::Send(Direct{kOther, 0, kPrepare.update})};
  TEST_ASSERT_TRUE(!result && result.error() == SendError::Fault);
  TEST_ASSERT_FALSE(Link::Send(Direct{kPeer, 0, kPrepare.update}).has_value());
  TEST_ASSERT_FALSE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_FALSE(Link::Discover(Target::Single).has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(1, Transport::sends);
}

void TestGoSurvivesFirstSendFailure() {
  using Transport = FakeTransport<struct Retry>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  Transport::next_error = SendError::Retryable;
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
  TEST_ASSERT_TRUE(Transport::go_ids[0] != Transport::go_ids[1]);
  TEST_ASSERT_TRUE(Transport::go_ids[0] != Transport::go_ids[2]);
  TEST_ASSERT_TRUE(Transport::go_ids[1] != Transport::go_ids[2]);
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
  Transport::go_errors[1] = SendError::Retryable;
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

void TestSecondGoFaultOverridesSuccess() {
  using Transport = FakeTransport<struct SecondFault>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Discover(Target::Single).has_value());
  Transport::go_errors[1] = SendError::Fault;
  const auto result{Link::BroadcastGo(kKey)};
  TEST_ASSERT_TRUE(!result && result.error() == SendError::Fault);
  TEST_ASSERT_EQUAL_UINT32(2, Transport::broadcasts);
}

void TestGoOnlyThirdSendSucceeds() {
  using Transport = FakeTransport<struct ThirdOnly>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  Transport::go_errors = {SendError::Retryable, SendError::Retryable, std::nullopt};
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

void TestGoOnlyFirstSendSucceeds() {
  using Transport = FakeTransport<struct FirstOnly>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  Transport::go_errors = {std::nullopt, SendError::Retryable, SendError::Retryable};
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

void TestAllGoSendsFail() {
  using Transport = FakeTransport<struct AllRetryable>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  Transport::go_errors.fill(SendError::Retryable);
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey) == std::unexpected{SendError::Retryable});
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

void TestThirdGoFaultOverridesSuccess() {
  using Transport = FakeTransport<struct ThirdFault>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  Transport::go_errors[2] = SendError::Fault;
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey) == std::unexpected{SendError::Fault});
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

namespace usb = controller::serial;
using usb::Command;
using usb::ReadMode;
using usb::Status;

struct Exchange {
  Command command;
  Status expected;
  usb::Bytes payload{};
  ReadMode body{ReadMode::Blocking};
  ReadMode delimiter{ReadMode::Blocking};
  std::span<const ReadMode> empty_reads{};
};

template <typename Scenario>
struct TestPolicy {
  using Transport = FakeTransport<Scenario>;
  using Radio = controller::Radio<Transport>;
  using Serial = TestPolicy;

  inline static std::span<const Exchange> script;
  inline static std::uint32_t id{};
  inline static bool waiting{};
  inline static std::size_t empty_reads{};

  static timing::LocalTime Now() { return Transport::now; }

  static int Read(std::span<std::uint8_t> bytes, ReadMode mode) {
    if (script.empty()) {
      return -1;
    }
    const auto& step{script.front()};
    if (empty_reads < step.empty_reads.size()) {
      TEST_ASSERT_TRUE(mode == step.empty_reads[empty_reads]);
      ++empty_reads;
      if (mode == ReadMode::OneTick) {
        Transport::now += std::chrono::milliseconds{10};
      }
      return 0;
    }
    if (!waiting) {
      TEST_ASSERT_TRUE(mode == step.body);
      waiting = true;
      const auto size{usb::Encode(bytes, {
        std::to_underlying(step.command), ++id, step.payload
      })};
      // Split before the delimiter to exercise polling during a frame.
      return static_cast<int>(size) - 1;
    }
    TEST_ASSERT_TRUE(mode == step.delimiter);
    bytes[0] = 0;
    // Direct tests inject the reply inside Send() instead.
    if (Transport::deferred_reply && step.command != Command::Direct) {
      Transport::reply = std::exchange(Transport::deferred_reply, std::nullopt);
    }
    return 1;
  }

  static void Write(usb::Bytes reply) {
    std::array<std::uint8_t, 64> buffer{};
    TEST_ASSERT_TRUE(waiting && !reply.empty() && reply.size() <= buffer.size());
    TEST_ASSERT_EQUAL_UINT32(0, reply.back());
    std::ranges::copy(reply, buffer.begin());
    const auto frame{usb::Decode(std::span{buffer}.first(reply.size() - 1))};
    const auto& step{script.front()};
    TEST_ASSERT_TRUE(frame && frame->id == id && !frame->payload.empty());
    TEST_ASSERT_EQUAL_HEX8(std::to_underlying(step.command) | 0x80, frame->opcode);
    TEST_ASSERT_EQUAL_HEX8(std::to_underlying(step.expected), frame->payload[0]);
    const auto data{frame->payload.subspan(1)};
    if (step.expected == Status::Preparing || step.expected == Status::Ready ||
        step.expected == Status::Failed) {
      TEST_ASSERT_TRUE(data.size() >= 8);
      TEST_ASSERT_TRUE(protocol::DecodeCueKey(data.first<8>()) == kKey);
      const unsigned total{Transport::multi ? 2u : 1u};
      if (step.command == Command::Status) {
        const auto progress{data.last(3)};
        TEST_ASSERT_EQUAL_UINT32(total, progress[0]);
        TEST_ASSERT_EQUAL_UINT32(step.expected == Status::Ready ? total : 0u,
                                 progress[1]);
        TEST_ASSERT_EQUAL_UINT32(0, progress[2]);
      }
      if (step.expected != Status::Preparing) {
        TEST_ASSERT_TRUE(data.size() >= 12);
        TEST_ASSERT_EQUAL_UINT32(total, protocol::ReadUint32LE(data, 8));
      }
      if (step.expected == Status::Ready) {
        TEST_ASSERT_EQUAL_UINT32(23, data.size());
        TEST_ASSERT_EQUAL_UINT32(0, protocol::ReadUint32LE(data, 12));
      }
    } else if (step.command == Command::Ping && step.expected == Status::Ok) {
      TEST_ASSERT_TRUE(std::ranges::equal(data, kPeer));
    } else {
      TEST_ASSERT_TRUE(data.empty());
    }
    waiting = false;
    empty_reads = 0;
    script = script.subspan(1);
  }

  static void Run(std::initializer_list<Exchange> exchanges) {
    script = exchanges;
    TEST_ASSERT_EQUAL_INT(ESP_OK, Radio::Init());
    static controller::Application<TestPolicy> application{kKey.session_id};
    application.Run();
    TEST_ASSERT_TRUE(script.empty() && !waiting);
  }
};

constexpr std::array<std::uint8_t, 11> kSingle{1, 2, 2, 3, 4, 5, 6, 1, 0, 42, 0};
constexpr std::array<std::uint8_t, 11> kDirect{2, 2, 3, 4, 5, 7, 0, 1, 0, 7, 0};
constexpr std::array<std::uint8_t, 8> kGoKey{17, 0, 0, 0, 1, 0, 0, 0};

constexpr std::array<std::uint8_t, 26> kMulti{
  2,
  2, 2, 3, 4, 5, 6, 1, 0, 42, 0,
  2, 2, 3, 4, 5, 7, 0x20, 0, 7, 0, 0xF4, 1, 0, 0, 0
};

void TestApplicationPreparesAndBroadcastsGo() {
  using Policy = TestPolicy<struct Confirmed>;
  Policy::Transport::deferred_status = CommandId::ResponseOk;
  Policy::Run({
    {Command::Ping, Status::Ok},
    {Command::Prepare, Status::Preparing, kSingle},
    {Command::Status, Status::Ready, {}, ReadMode::NonBlocking, ReadMode::OneTick},
    {Command::Go, Status::Ok, kGoKey},
    {Command::Status, Status::Idle},
  });
  TEST_ASSERT_EQUAL_UINT32(3, Policy::Transport::broadcasts);
  TEST_ASSERT_EQUAL_UINT32(5, Policy::Transport::sends);
}

void TestUsbTimeoutsDriveRetryWithoutInput() {
  using Policy = TestPolicy<struct MissingAck>;
  Policy::Transport::multi = true;
  Policy::Transport::drop_prepare = true;
  // After Busy, only timed reads advance the clock until the retry.
  constexpr std::array silent{
    ReadMode::OneTick, ReadMode::OneTick, ReadMode::OneTick,
    ReadMode::OneTick, ReadMode::OneTick,
    ReadMode::NonBlocking
  };
  Policy::Run({
    {Command::Prepare, Status::Preparing, kMulti},
    // The second ACK alone cannot finish this cue.
    {Command::Prepare, Status::Busy, kMulti, ReadMode::NonBlocking, ReadMode::NonBlocking},
    {Command::Go, Status::Ok, kGoKey, ReadMode::Blocking, ReadMode::Blocking, silent},
  });
  TEST_ASSERT_TRUE(
    Policy::Now() == timing::LocalTime{} + controller::Preparation::kAckTimeout
  );
  TEST_ASSERT_EQUAL_UINT32(6, Policy::Transport::sends);
}

void TestQueuedConflictBlocksGo() {
  using Policy = TestPolicy<struct Conflict>;
  Policy::Transport::deferred_status = CommandId::ResponseConflict;
  Policy::Run({
    {Command::Ping, Status::Ok},
    {Command::Prepare, Status::Preparing, kSingle},
    {Command::Go, Status::Cue, kGoKey, ReadMode::NonBlocking, ReadMode::OneTick},
    {Command::Status, Status::Failed},
  });
  TEST_ASSERT_EQUAL_UINT32(0, Policy::Transport::broadcasts);
}

void TestManualGoDoesNotWaitForAck() {
  using Policy = TestPolicy<struct EarlyGo>;
  Policy::Transport::drop_prepare = true;
  Policy::Run({
    {Command::Prepare, Status::Preparing, kSingle},
    {Command::Go, Status::BroadcastUnconfirmed, kGoKey,
     ReadMode::NonBlocking, ReadMode::OneTick},
    {Command::Status, Status::Idle},
  });
  TEST_ASSERT_TRUE(Policy::Now() == timing::LocalTime{});
  TEST_ASSERT_EQUAL_UINT32(3, Policy::Transport::broadcasts);
  TEST_ASSERT_EQUAL_UINT32(4, Policy::Transport::sends);
}

void TestQueuedAckConfirmsGo() {
  using Policy = TestPolicy<struct ConfirmAtGo>;
  Policy::Transport::deferred_status = CommandId::ResponseOk;
  Policy::Run({
    {Command::Ping, Status::Ok},
    {Command::Prepare, Status::Preparing, kSingle},
    {Command::Go, Status::Ok, kGoKey, ReadMode::NonBlocking, ReadMode::OneTick},
  });
  TEST_ASSERT_EQUAL_UINT32(3, Policy::Transport::broadcasts);
}

void TestRadioFaultConsumesGo() {
  using Policy = TestPolicy<struct FaultAtGo>;
  Policy::Transport::go_errors[1] = SendError::Fault;
  Policy::Run({
    {Command::Ping, Status::Ok},
    {Command::Prepare, Status::Preparing, kSingle},
    {Command::Go, Status::RadioFault, kGoKey, ReadMode::NonBlocking},
    {Command::Go, Status::Cue, kGoKey},
    {Command::Status, Status::Idle},
  });
  TEST_ASSERT_EQUAL_UINT32(2, Policy::Transport::broadcasts);
}

void TestMultiPrepareAndInvalidReplacement() {
  using Policy = TestPolicy<struct Multi>;
  Policy::Transport::multi = true;
  constexpr auto& cue{kMulti};
  auto duplicate{cue};
  duplicate[16] = 6;
  auto multicast{cue};
  multicast[11] = 3;
  const auto truncated{std::span{cue}.first(25)};
  Policy::Run({
    {Command::Prepare, Status::InvalidPayload, truncated},
    {Command::Prepare, Status::Preparing, cue},
    // The second ACK arrives while reading this replacement. Validate it
    // instead of returning Busy, and keep the original cue available for GO.
    {Command::Prepare, Status::InvalidPayload, truncated,
     ReadMode::NonBlocking, ReadMode::NonBlocking},
    {Command::Status, Status::Ready},
    {Command::Prepare, Status::InvalidPayload, duplicate},
    {Command::Prepare, Status::InvalidPayload, multicast},
    {Command::Prepare, Status::InvalidPayload, truncated},
    {Command::Status, Status::Ready},
    {Command::Go, Status::Ok, kGoKey},
    {Command::Status, Status::Idle},
  });
  TEST_ASSERT_EQUAL_UINT32(0, Policy::Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(3, Policy::Transport::broadcasts);
  TEST_ASSERT_EQUAL_UINT32(5, Policy::Transport::sends);
}

void TestDirectDuringPrepareKeepsAckAndKey() {
  using Policy = TestPolicy<struct During>;
  Policy::Transport::deferred_status = CommandId::ResponseOk;
  Policy::Run({
    {Command::Prepare, Status::Preparing, kSingle},
    {Command::Direct, Status::Ok, kDirect, ReadMode::NonBlocking, ReadMode::OneTick},
    {Command::Status, Status::Ready},
    {Command::Direct, Status::Ok, kDirect},
    {Command::Go, Status::Ok, kGoKey},
    {Command::Direct, Status::Ok, kDirect},
  });
  TEST_ASSERT_EQUAL_UINT32(7, Policy::Transport::sends);
  TEST_ASSERT_EQUAL_UINT32(1, Policy::Transport::adds);
}

void TestFailedDirectDoesNotRetryOrCancelCue() {
  using Policy = TestPolicy<struct FailedDirect>;
  Policy::Transport::deferred_status = CommandId::ResponseOk;
  Policy::Transport::direct_error = SendError::Retryable;
  Policy::Run({
    {Command::Prepare, Status::Preparing, kSingle},
    {Command::Direct, Status::Send, kDirect, ReadMode::NonBlocking, ReadMode::OneTick},
    {Command::Status, Status::Ready},
    {Command::Go, Status::Ok, kGoKey},
  });
  TEST_ASSERT_EQUAL_UINT32(5, Policy::Transport::sends);
}

void TestPrepareRetryPreservesDirectPeer() {
  using Transport = FakeTransport<struct Restore>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  static controller::Cue cue{kKey.session_id};
  TEST_ASSERT_TRUE(cue.Begin(kPeer, kPrepare.update));
  Transport::drop_prepare = true;
  TEST_ASSERT_TRUE(cue.TryStartAttempt({}));
  const auto first{Link::Send(cue.target(), cue.prepare())};
  TEST_ASSERT_TRUE(first.has_value());
  cue.Sent(*first, {});
  const auto direct{Link::Send(Direct{kOther, 0, kPrepare.update})};
  TEST_ASSERT_TRUE(direct && *direct != *first);
  cue.HandleReply({kOther, *direct, CommandId::ResponseOk, {}});
  TEST_ASSERT_TRUE(cue.state() == controller::CueState::Preparing);
  Transport::now += controller::Preparation::kAckTimeout;
  TEST_ASSERT_TRUE(cue.TryStartAttempt(Transport::now));
  const auto retry{Link::Send(cue.target(), cue.prepare())};
  TEST_ASSERT_TRUE(retry && *retry != *direct);
  cue.Sent(*retry, Transport::now);
  Reply ack{};
  TEST_ASSERT_TRUE(Link::Receive(ack));
  cue.HandleReply(ack);
  TEST_ASSERT_TRUE(cue.state() == controller::CueState::Ready);
  TEST_ASSERT_TRUE(Transport::last_destination == espnow::kBroadcastMac);
  TEST_ASSERT_TRUE(Transport::active == kOther);
  TEST_ASSERT_EQUAL_UINT32(1, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
  TEST_ASSERT_EQUAL_UINT32(2, cue.attempts());
}

void TestDirectPayloadValidation() {
  const auto decoded{controller::DecodeDirect(kDirect)};
  TEST_ASSERT_TRUE(decoded && decoded->address == kOther);
  TEST_ASSERT_TRUE(decoded->update.transition(light::Parameter::Red).to == 7);
  for (std::size_t n{}; n < kDirect.size(); ++n) {
    TEST_ASSERT_FALSE(controller::DecodeDirect(
      std::span{kDirect}.first(n)
    ).has_value());
  }
  std::array<std::uint8_t, 12> extra{};
  std::ranges::copy(kDirect, extra.begin());
  TEST_ASSERT_FALSE(controller::DecodeDirect(extra).has_value());
  auto bytes{kDirect};
  bytes[6] = 9;
  TEST_ASSERT_FALSE(controller::DecodeDirect(bytes).has_value());
  std::fill_n(bytes.begin(), 6, 255);
  TEST_ASSERT_TRUE(controller::DecodeDirect(bytes).has_value());
  bytes[6] = 0;
  TEST_ASSERT_TRUE(controller::DecodeDirect(bytes).has_value());
  bytes[0] = 1;
  TEST_ASSERT_FALSE(controller::DecodeDirect(bytes).has_value());
  std::fill_n(bytes.begin(), 6, 0);
  TEST_ASSERT_FALSE(controller::DecodeDirect(bytes).has_value());
}

void TestMalformedRequestsHaveNoEffect() {
  using Policy = TestPolicy<struct Invalid>;
  constexpr std::array<std::uint8_t, 8> zero{};
  Policy::Run({
    {Command::Go, Status::InvalidPayload},
    {Command::Go, Status::InvalidPayload, zero},
    {Command::Ping, Status::InvalidPayload, kGoKey},
    {Command::Direct, Status::InvalidPayload, kGoKey},
    {static_cast<Command>(5), Status::Unknown},
    {static_cast<Command>(7), Status::Unknown},
    {static_cast<Command>(8), Status::Unknown},
    {static_cast<Command>(9), Status::Unknown},
    {static_cast<Command>(10), Status::Unknown},
    {static_cast<Command>(0x70), Status::Unknown},
    {Command::Echo, Status::Ok},
  });
  TEST_ASSERT_EQUAL_UINT32(0, Policy::Transport::sends);
}

}  // namespace

int RunControllerRadioTests() {
  UNITY_BEGIN();
  RUN_TEST(TestAddressedPrepareWireFormat);
  RUN_TEST(TestOnlyAddressedReceiverMayReply);
  RUN_TEST(TestAddressedPrepareRejectsInvalidTargets);
  RUN_TEST(TestAddressedPrepareBounds);
  RUN_TEST(TestRadioRequiresInitialization);
  RUN_TEST(TestRadioFailureConsumesAttempt);
  RUN_TEST(TestDiscoveryReportsAddressWithoutAddingPeer);
  RUN_TEST(TestRadioSendsOnlyEncodedBytes);
  RUN_TEST(TestPrepareNeedsNoUnicastPeer);
  RUN_TEST(TestPrepareChangesAckSourceWithoutSwitchingPeers);
  RUN_TEST(TestDirectAddsPeerAfterPrepare);
  RUN_TEST(TestBroadcastsPreserveUnicastPeer);
  RUN_TEST(TestInvalidPrepareTargetPreservesPeer);
  RUN_TEST(TestFailedAddLeavesSlotEmptyForRetry);
  RUN_TEST(TestFailedRemovalStopsRadio);
  RUN_TEST(TestGoSurvivesFirstSendFailure);
  RUN_TEST(TestRadioFaultStopsFurtherSends);
  RUN_TEST(TestGoSurvivesSecondSendFailure);
  RUN_TEST(TestSecondGoFaultOverridesSuccess);
  RUN_TEST(TestGoOnlyThirdSendSucceeds);
  RUN_TEST(TestGoOnlyFirstSendSucceeds);
  RUN_TEST(TestAllGoSendsFail);
  RUN_TEST(TestThirdGoFaultOverridesSuccess);
  RUN_TEST(TestManualGoDoesNotWaitForAck);
  RUN_TEST(TestApplicationPreparesAndBroadcastsGo);
  RUN_TEST(TestUsbTimeoutsDriveRetryWithoutInput);
  RUN_TEST(TestQueuedConflictBlocksGo);
  RUN_TEST(TestQueuedAckConfirmsGo);
  RUN_TEST(TestRadioFaultConsumesGo);
  RUN_TEST(TestMultiPrepareAndInvalidReplacement);
  RUN_TEST(TestDirectDuringPrepareKeepsAckAndKey);
  RUN_TEST(TestFailedDirectDoesNotRetryOrCancelCue);
  RUN_TEST(TestPrepareRetryPreservesDirectPeer);
  RUN_TEST(TestDirectPayloadValidation);
  RUN_TEST(TestMalformedRequestsHaveNoEffect);
  return UNITY_END();
}

}  // namespace tests
