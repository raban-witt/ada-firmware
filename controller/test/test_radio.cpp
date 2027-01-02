#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <initializer_list>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

#include <unity.h>

#include "boundary_update.hpp"
#include "control/instruction.hpp"
#include "control/timeline.hpp"
#include "controller/application.hpp"
#include "controller/direct.hpp"
#include "controller/mapping.hpp"
#include "controller/midi.hpp"
#include "controller/radio.hpp"
#include "espnow/addressed_prepare.hpp"
#include "espnow/types.hpp"
#include "light/update.hpp"
#include "protocol/direct.hpp"
#include "protocol/update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using controller::Direct;
using controller::Radio;
using controller::Reply;
using controller::SendError;
using controller::Target;
using protocol::CommandId;

constexpr espnow::MacAddress kPeer{2, 2, 3, 4, 5, 6};
constexpr espnow::MacAddress kOther{2, 2, 3, 4, 5, 7};
constexpr protocol::CueKey kKey{17, 1};
constexpr auto kPrepare{[] {
  protocol::Prepare prepare{.key = kKey};
  if (!prepare.update
         .Assign(light::Parameter::Red, control::MakeTimeline({{.to = 42}}))) {
    return protocol::Prepare{};
  }
  return prepare;
}()};

using espnow::AddressedPrepare;
static_assert(protocol::Command<AddressedPrepare>);
static_assert(espnow::kMaxPayloadSize == 250);
static_assert(AddressedPrepare::Fits(updates::kPrepareAtLimit));
static_assert(!AddressedPrepare::Fits(updates::kPrepareTooLarge));
static_assert(
  protocol::UpdateCodec::EncodedLength(updates::kPrepareAtLimit) == 232
);
static_assert(
  protocol::UpdateCodec::EncodedLength(updates::kPrepareTooLarge) == 233
);
static_assert(
  protocol::UpdateCodec::EncodedLength(updates::kDirectAtLimit) == 246
);
static_assert(
  protocol::UpdateCodec::EncodedLength(updates::kDirectTooLarge) == 247
);

static_assert(
  std::ranges::all_of(
    controller::detail::kPresets,
    [](const auto& preset) {
      return AddressedPrepare::Fits(*controller::PresetFor(preset.note));
    }
  ),
  "MIDI preset exceeds the addressed Prepare payload limit"
);

void TestAddressedPrepareWireFormat() {
  constexpr AddressedPrepare command{kPeer, kPrepare};
  constexpr std::array<std::uint8_t, 24> expected{0x34, 0x12, 0, 0x20, 2,  2,
                                                  3,    4,    5, 6,    17, 0,
                                                  0,    0,    1, 0,    0,  0,
                                                  1,    0x01, 1, 0,    42, 0};
  std::array<std::uint8_t, espnow::kMaxPayloadSize> bytes{};
  const auto size{protocol::EncodePacket(bytes, 0x1234, 0, command)};
  TEST_ASSERT_TRUE(size == expected.size());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), bytes.data(), expected.size());
  const auto payload{std::span{expected}.subspan<protocol::Header::kLength>()};
  AddressedPrepare decoded{};
  TEST_ASSERT_TRUE(AddressedPrepare::DecodeInto(payload, decoded));
  TEST_ASSERT_TRUE(decoded == command);
}

void TestOnlyAddressedReceiverMayReply() {
  AddressedPrepare decoded{};
  using espnow::kBroadcastMac;
  // A complete target with a missing body permits only that target to NACK.
  TEST_ASSERT_TRUE(AddressedPrepare::IsFor(kBroadcastMac, kPeer, kPeer));
  TEST_ASSERT_FALSE(AddressedPrepare::DecodeInto(kPeer, decoded));
  TEST_ASSERT_FALSE(AddressedPrepare::IsFor(kBroadcastMac, kPeer, kOther));
  TEST_ASSERT_FALSE(AddressedPrepare::IsFor(kPeer, kPeer, kPeer));
  TEST_ASSERT_FALSE(
    AddressedPrepare::IsFor(kBroadcastMac, kBroadcastMac, kPeer)
  );
  TEST_ASSERT_FALSE(
    AddressedPrepare::IsFor(kBroadcastMac, std::span{kPeer}.first(5), kPeer)
  );
}

void TestAddressedPrepareRejectsInvalidTargets() {
  AddressedPrepare decoded{};
  std::array<std::uint8_t, espnow::kMaxPayloadSize> bytes{};
  const AddressedPrepare valid{kPeer, kPrepare};
  const auto size{valid.Encode(bytes)};
  TEST_ASSERT_TRUE(size.has_value());
  constexpr espnow::MacAddress multicast{1, 2, 3, 4, 5, 6};
  for (const auto& target :
       {espnow::MacAddress{}, multicast, espnow::kBroadcastMac}) {
    const AddressedPrepare invalid{target, kPrepare};
    TEST_ASSERT_FALSE(invalid.Encode(bytes).has_value());
    std::ranges::copy(target, bytes.begin());
    const auto payload{std::span{bytes}.first(*size)};
    TEST_ASSERT_FALSE(AddressedPrepare::DecodeInto(payload, decoded));
  }
}

void TestAddressedPrepareBounds() {
  AddressedPrepare decoded{};
  std::array<std::uint8_t, espnow::kMaxPayloadSize> bytes{};
  const AddressedPrepare command{kPeer, kPrepare};
  const auto size{command.Encode(bytes)};
  TEST_ASSERT_TRUE(size.has_value());
  for (std::size_t n{}; n < *size; ++n) {
    auto part{std::span{bytes}.first(n)};
    TEST_ASSERT_FALSE(AddressedPrepare::DecodeInto(part, decoded));
    TEST_ASSERT_FALSE(command.Encode(part).has_value());
  }
  const auto extra{std::span{bytes}.first(*size + 1)};
  TEST_ASSERT_FALSE(AddressedPrepare::DecodeInto(extra, decoded));
  const AddressedPrepare invalid{kPeer, {}};
  TEST_ASSERT_FALSE(invalid.Encode(bytes).has_value());
}

// Each test gets its own static transport and Radio specialization.
template <typename Scenario>
struct FakeTransport {
  inline static esp_err_t init_result{ESP_OK};
  inline static unsigned starts{};
  inline static unsigned sends{};
  inline static std::size_t last_size{};
  inline static unsigned adds{};
  inline static unsigned removals{};
  inline static std::uint8_t last_group{};
  inline static bool drop_prepare{};
  inline static const protocol::Prepare* expected_prepare{&kPrepare};
  inline static timing::LocalTime now{};
  inline static bool fail_add{};
  inline static bool fail_remove{};
  inline static std::optional<espnow::MacAddress> active;
  inline static espnow::MacAddress last_destination{};
  inline static bool overflow{};
  inline static std::optional<Reply> reply;
  inline static std::optional<SendError> next_error;
  inline static std::array<std::optional<SendError>, 3> go_errors{};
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

  static std::expected<void, SendError>
  Send(const espnow::MacAddress& address, espnow::PayloadView data) {
    ++sends;
    last_size = data.size();
    last_destination = address;
    if (address != espnow::kBroadcastMac && active != address) {
      return std::unexpected{SendError::Fault};
    }
    const auto header{
      protocol::Header::Decode(data.first<protocol::Header::kLength>())
    };
    if (!header || (header->command_id != CommandId::Direct &&
                    header->group_id != protocol::kNoGroup)) {
      return std::unexpected{SendError::Fault};
    }
    const auto payload{data.subspan(protocol::Header::kLength)};
    auto source{kPeer};
    switch (header->command_id) {
      case CommandId::Ping:
        if (address != espnow::kBroadcastMac || !payload.empty()) {
          return std::unexpected{SendError::Fault};
        }
        break;
      case CommandId::Prepare: {
        AddressedPrepare command{};
        if (address != espnow::kBroadcastMac ||
            !AddressedPrepare::DecodeInto(payload, command)) {
          return std::unexpected{SendError::Fault};
        }
        source = command.target;
        if (command.prepare != *expected_prepare) {
          return std::unexpected{SendError::Fault};
        }
        break;
      }
      case CommandId::Direct: {
        light::Update update{};
        last_group = header->group_id;
        if (!protocol::Direct::DecodeInto(payload, update)) {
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
    if (header->command_id == CommandId::Prepare && drop_prepare) {
      drop_prepare = false;
      return {};
    }
    if (header->command_id == CommandId::Ping ||
        header->command_id == CommandId::Prepare) {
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
  TEST_ASSERT_FALSE(Link::Send(kPeer, 0, {}).has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::sends);
  TEST_ASSERT_TRUE(Link::Send(kPeer, 0, kPrepare.update).has_value());
  TEST_ASSERT_EQUAL_UINT32(10, Transport::last_size);
  TEST_ASSERT_EQUAL_UINT32(2, Transport::sends);
}

void TestRadioPacketLimitsAndInvalidCommands() {
  using Transport = FakeTransport<struct PacketLimits>;
  using Link = Radio<Transport>;
  constexpr auto invalid = std::unexpected{SendError::Invalid};
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());

  const auto first{Link::Send(kPeer, 0, updates::kDirectAtLimit)};
  TEST_ASSERT_TRUE(first.has_value());
  TEST_ASSERT_EQUAL_UINT32(250, Transport::last_size);

  TEST_ASSERT_TRUE(Link::Send(kOther, 0, {}) == invalid);
  TEST_ASSERT_TRUE(Link::Send(kOther, 1, kPrepare.update) == invalid);

  constexpr espnow::MacAddress multicast{1, 2, 3, 4, 5, 6};

  TEST_ASSERT_TRUE(
    Link::Send(espnow::MacAddress{}, 0, kPrepare.update) == invalid
  );
  TEST_ASSERT_TRUE(Link::Send(multicast, 0, kPrepare.update) == invalid);

  TEST_ASSERT_TRUE(Link::Send(kOther, 0, updates::kDirectTooLarge) == invalid);
  TEST_ASSERT_TRUE(
    Link::Send(kOther, {kKey, updates::kPrepareTooLarge}) == invalid
  );
  TEST_ASSERT_TRUE(Link::BroadcastGo({}) == invalid);
  TEST_ASSERT_EQUAL_UINT32(1, Transport::sends);
  TEST_ASSERT_EQUAL_UINT32(1, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
  TEST_ASSERT_TRUE(Transport::active == kPeer);

  static constexpr protocol::Prepare exact{kKey, updates::kPrepareAtLimit};
  Transport::expected_prepare = &exact;
  const auto second{Link::Send(kOther, exact)};
  TEST_ASSERT_TRUE(second && *second == *first + 1);
  TEST_ASSERT_EQUAL_UINT32(250, Transport::last_size);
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
  TEST_ASSERT_TRUE(Link::Send(kPeer, 0, kPrepare.update).has_value());
  TEST_ASSERT_TRUE(Transport::last_destination == kPeer);
  TEST_ASSERT_EQUAL_UINT32(1, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
}

void TestBroadcastsPreserveUnicastPeer() {
  using Transport = FakeTransport<struct Broadcast>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(kOther, 0, kPrepare.update).has_value());
  TEST_ASSERT_TRUE(Link::Discover(Target::All).has_value());
  TEST_ASSERT_TRUE(Link::Send(kPeer, kPrepare).has_value());
  for (std::uint8_t group : {0, 1, 255}) {
    const auto sent{Link::Send(espnow::kBroadcastMac, group, kPrepare.update)};
    TEST_ASSERT_TRUE(sent.has_value());
    TEST_ASSERT_EQUAL_UINT32(group, Transport::last_group);
  }
  TEST_ASSERT_TRUE(Transport::last_destination == espnow::kBroadcastMac);
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_TRUE(Link::Send(kOther, 0, kPrepare.update).has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
}

void TestInvalidPrepareTargetPreservesPeer() {
  using Transport = FakeTransport<struct InvalidAddress>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(kPeer, 0, kPrepare.update).has_value());
  constexpr espnow::MacAddress multicast{1, 2, 3, 4, 5, 6};
  for (const auto& address :
       {espnow::MacAddress{}, multicast, espnow::kBroadcastMac}) {
    TEST_ASSERT_TRUE(
      Link::Send(address, kPrepare) == std::unexpected{SendError::Invalid}
    );
  }
  TEST_ASSERT_EQUAL_UINT32(1, Transport::sends);
  TEST_ASSERT_EQUAL_UINT32(0, Transport::removals);
  TEST_ASSERT_TRUE(Link::Send(kPeer, 0, kPrepare.update).has_value());
}

void TestFailedAddLeavesSlotEmptyForRetry() {
  using Transport = FakeTransport<struct FailedAdd>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(kPeer, 0, kPrepare.update).has_value());
  Transport::fail_add = true;
  const auto result{Link::Send(kOther, 0, kPrepare.update)};
  TEST_ASSERT_TRUE(!result && result.error() == SendError::Retryable);
  TEST_ASSERT_FALSE(Transport::active.has_value());
  TEST_ASSERT_EQUAL_UINT32(1, Transport::sends);
  Transport::fail_add = false;
  TEST_ASSERT_TRUE(Link::Send(kOther, 0, kPrepare.update).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::adds);
  TEST_ASSERT_EQUAL_UINT32(1, Transport::removals);
}

void TestFailedRemovalStopsRadio() {
  using Transport = FakeTransport<struct FailedRemoval>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  TEST_ASSERT_TRUE(Link::Send(kPeer, 0, kPrepare.update).has_value());
  Transport::fail_remove = true;
  const auto result{Link::Send(kOther, 0, kPrepare.update)};
  TEST_ASSERT_TRUE(!result && result.error() == SendError::Fault);
  TEST_ASSERT_FALSE(Link::Send(kPeer, 0, kPrepare.update).has_value());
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
  Transport::go_errors = {
    SendError::Retryable,
    SendError::Retryable,
    std::nullopt
  };
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

void TestGoOnlyFirstSendSucceeds() {
  using Transport = FakeTransport<struct FirstOnly>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  Transport::go_errors = {
    std::nullopt,
    SendError::Retryable,
    SendError::Retryable
  };
  TEST_ASSERT_TRUE(Link::BroadcastGo(kKey).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

void TestAllGoSendsFail() {
  using Transport = FakeTransport<struct AllRetryable>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  Transport::go_errors.fill(SendError::Retryable);
  TEST_ASSERT_TRUE(
    Link::BroadcastGo(kKey) == std::unexpected{SendError::Retryable}
  );
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

void TestThirdGoFaultOverridesSuccess() {
  using Transport = FakeTransport<struct ThirdFault>;
  using Link = Radio<Transport>;
  TEST_ASSERT_EQUAL_INT(ESP_OK, Link::Init());
  Transport::go_errors[2] = SendError::Fault;
  TEST_ASSERT_TRUE(
    Link::BroadcastGo(kKey) == std::unexpected{SendError::Fault}
  );
  TEST_ASSERT_EQUAL_UINT32(3, Transport::broadcasts);
}

using controller::midi::Packet;
using controller::midi::WaitMode;

// Literal USB-MIDI bytes keep the tests independent of the decoder constants.
constexpr Packet ExecuteNote(std::uint8_t note) {
  return {0x09, 0x91, note, 100};
}
constexpr Packet PrepareNote(std::uint8_t note) {
  return {0x09, 0x92, note, 100};
}
constexpr Packet kQuiet{0x0E, 0xE0, 0, 0};
constexpr Packet kLoud{0x0E, 0xE0, 127, 127};

struct MidiInput {
  inline static std::span<const Packet> pending;

  static std::optional<Packet> Read() {
    if (pending.empty()) {
      return std::nullopt;
    }
    const auto packet{pending.front()};
    pending = pending.subspan(1);
    return packet;
  }
};

struct MidiRadio {
  inline static unsigned directs{};
  inline static unsigned go_calls{};
  inline static protocol::CueKey go_key{};
  inline static unsigned prepares{};
  inline static Direct direct{};
  inline static espnow::MacAddress target{};
  inline static protocol::Prepare prepare{};
  inline static protocol::PacketId id{};
  inline static std::optional<Reply> reply;
  inline static std::optional<SendError> next_error;

  static controller::SendResult Result() {
    if (const auto error{std::exchange(next_error, std::nullopt)}) {
      return std::unexpected{*error};
    }
    return ++id;
  }

  static controller::SendResult Send(
    const espnow::MacAddress& address,
    std::uint8_t group_id,
    const light::Update& update
  ) {
    ++directs;
    direct = Direct{address, group_id, update};
    return Result();
  }

  static controller::SendResult
  Send(const espnow::MacAddress& address, const protocol::Prepare& command) {
    ++prepares;
    target = address;
    prepare = command;
    return Result();
  }

  // Count logical GO requests. Radio tests cover the three broadcasts.
  static std::expected<void, SendError> BroadcastGo(protocol::CueKey key) {
    ++go_calls;
    go_key = key;
    if (const auto error{std::exchange(next_error, std::nullopt)}) {
      return std::unexpected{*error};
    }
    return {};
  }

  static bool Receive(Reply& result) {
    if (!reply) {
      return false;
    }
    result = *reply;
    reply.reset();
    return true;
  }
};

struct MidiPolicy {
  using Midi = MidiInput;
  using Radio = MidiRadio;
  inline static timing::LocalTime now{};
  static timing::LocalTime Now() {
    return now;
  }
};

using App = controller::Application<MidiPolicy>;

App& NewApplication(protocol::SessionId session = 17) {
  // Keep the receiver table off the test task's stack.
  static std::optional<App> app;
  MidiInput::pending = {};
  MidiPolicy::now = {};
  MidiRadio::directs = 0;
  MidiRadio::go_calls = 0;
  MidiRadio::go_key = {};
  MidiRadio::prepares = 0;
  MidiRadio::id = 0;
  MidiRadio::reply.reset();
  MidiRadio::next_error.reset();
  return app.emplace(session);
}

void Step(
  App& app,
  WaitMode expected,
  std::initializer_list<Packet> packets = {}
) {
  MidiInput::pending = {packets.begin(), packets.size()};
  const auto mode{app.Process()};
  TEST_ASSERT_TRUE(MidiInput::pending.empty());
  MidiInput::pending = {};
  TEST_ASSERT_TRUE(mode == expected);
}

void TestMidiIgnoresUnrelatedMessages() {
  auto& app{NewApplication()};
  Step(
    app,
    WaitMode::Blocking,
    {{0x08, 0x81, 60, 64},
     {0x09, 0x91, 60, 0},
     {0x09, 0x92, 61, 0},
     {0x09, 0x90, 60, 100},
     {0x0B, 0xB1, 60, 100},
     ExecuteNote(59),
     PrepareNote(67),
     kLoud}
  );
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::directs);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::prepares);
}

void TestMidiPresetAndPitchBendTimelines() {
  using light::Parameter;
  const auto preset{controller::PresetFor(61)};
  TEST_ASSERT_TRUE(preset && preset->mask() == Parameter::All);
  const auto blue = control::MakeTimeline({
    {.duration = 2'000'000, .to = 65535},
  });
  TEST_ASSERT_TRUE(
    preset->instruction(Parameter::Blue) == control::Instruction{blue}
  );

  const auto brightness{controller::BrightnessUpdate(16383)};
  TEST_ASSERT_TRUE(brightness.mask() == Parameter::Brightness);
  const auto full = control::MakeTimeline({{.to = 65535}});
  TEST_ASSERT_TRUE(
    brightness.instruction(Parameter::Brightness) == control::Instruction{full}
  );
}

void TestMidiDirectWithoutSession() {
  auto& app{NewApplication(0)};
  Step(
    app,
    WaitMode::Blocking,
    {PrepareNote(61), ExecuteNote(60), PrepareNote(62)}
  );
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::prepares);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::go_calls);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
  TEST_ASSERT_TRUE(MidiRadio::direct.address == controller::kAthom);
  TEST_ASSERT_TRUE(MidiRadio::direct.group_id == protocol::kNoGroup);
  TEST_ASSERT_TRUE(controller::PresetFor(60) == MidiRadio::direct.update);
}

void TestMidiCoalescesPitchBendIncludingZero() {
  auto& app{NewApplication()};
  Step(app, WaitMode::Blocking, {ExecuteNote(64)});
  TEST_ASSERT_TRUE(controller::PresetFor(64) == MidiRadio::direct.update);
  Step(app, WaitMode::Blocking, {kQuiet, kLoud, {0x0E, 0xE0, 1, 2}});
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::directs);
  TEST_ASSERT_TRUE(
    MidiRadio::direct.update == controller::BrightnessUpdate(257)
  );
  Step(app, WaitMode::Blocking, {kLoud, kQuiet, {0x0E, 0xE1, 127, 127}});
  TEST_ASSERT_TRUE(MidiRadio::direct.update == controller::BrightnessUpdate(0));
  Step(app, WaitMode::Blocking);
  TEST_ASSERT_EQUAL_UINT32(3, MidiRadio::directs);
}

void TestMidiExecutionDiscardsPendingBrightness() {
  auto& app{NewApplication()};
  Step(
    app,
    WaitMode::Blocking,
    {ExecuteNote(64), kLoud, ExecuteNote(66), kLoud}
  );
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::directs);
  TEST_ASSERT_TRUE(controller::PresetFor(66) == MidiRadio::direct.update);
}

void TestMidiPrepareDeduplicatesPendingAndReady() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  TEST_ASSERT_TRUE(MidiRadio::target == controller::kAthom);
  TEST_ASSERT_TRUE(MidiRadio::prepare.key == kKey);
  TEST_ASSERT_TRUE(controller::PresetFor(61) == MidiRadio::prepare.update);
  Step(
    app,
    WaitMode::OneTick,
    {PrepareNote(61), ExecuteNote(90), PrepareNote(90)}
  );
  MidiRadio::reply =
    Reply{controller::kAthom, MidiRadio::id, CommandId::ResponseOk, {}};
  Step(app, WaitMode::Blocking);
  Step(app, WaitMode::Blocking, {PrepareNote(61)});
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::prepares);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::directs);
}

void TestMidiReplacesPendingPrepareAndIgnoresOldAck() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  const auto first{MidiRadio::id};
  Step(app, WaitMode::NonBlocking, {PrepareNote(62)});
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::prepares);
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::prepare.key.cue_id);
  TEST_ASSERT_TRUE(controller::PresetFor(62) == MidiRadio::prepare.update);
  MidiRadio::reply =
    Reply{controller::kAthom, first, CommandId::ResponseOk, {}};
  Step(app, WaitMode::OneTick);
  MidiRadio::reply =
    Reply{controller::kAthom, MidiRadio::id, CommandId::ResponseOk, {}};
  Step(app, WaitMode::Blocking);
}

void TestMidiExecuteCancelsPendingRetry() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(62)});
  MidiPolicy::now += controller::Preparation::kAckTimeout;
  Step(app, WaitMode::Blocking, {ExecuteNote(62)});
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::prepares);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::go_calls);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
  TEST_ASSERT_TRUE(controller::PresetFor(62) == MidiRadio::direct.update);
}

void PrepareReady(App& app, std::uint8_t note) {
  Step(app, WaitMode::NonBlocking, {PrepareNote(note)});
  MidiRadio::reply =
    Reply{controller::kAthom, MidiRadio::id, CommandId::ResponseOk, {}};
  Step(app, WaitMode::Blocking);
}

void TestMidiReadyCueUsesGoOnce() {
  auto& app{NewApplication()};
  PrepareReady(app, 61);
  Step(app, WaitMode::Blocking, {ExecuteNote(61)});
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::go_calls);
  TEST_ASSERT_TRUE(MidiRadio::go_key == kKey);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::directs);

  // The key was consumed. A second manual trigger needs Direct.
  Step(app, WaitMode::Blocking, {ExecuteNote(61)});
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::go_calls);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
  TEST_ASSERT_TRUE(controller::PresetFor(61) == MidiRadio::direct.update);
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::prepare.key.cue_id);
}

void TestMidiQueuedAckAllowsGoForReplacement() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(60)});
  Step(app, WaitMode::NonBlocking, {PrepareNote(62)});
  const auto key{MidiRadio::prepare.key};
  TEST_ASSERT_EQUAL_UINT32(2, key.cue_id);

  // No intervening Process() call to drain the ACK before Execute().
  MidiRadio::reply =
    Reply{controller::kAthom, MidiRadio::id, CommandId::ResponseOk, {}};
  Step(app, WaitMode::Blocking, {ExecuteNote(62)});
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::go_calls);
  TEST_ASSERT_TRUE(MidiRadio::go_key == key);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::directs);
}

void TestMidiDifferentNoteDiscardsReadyCue() {
  auto& app{NewApplication()};
  PrepareReady(app, 61);
  Step(app, WaitMode::Blocking, {ExecuteNote(62)});
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
  TEST_ASSERT_TRUE(controller::PresetFor(62) == MidiRadio::direct.update);
  Step(app, WaitMode::Blocking, {ExecuteNote(61)});
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::directs);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::go_calls);
}

void TestMidiUnknownNotePreservesReadyCue() {
  auto& app{NewApplication()};
  PrepareReady(app, 61);
  Step(app, WaitMode::Blocking, {ExecuteNote(90)});
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::go_calls);
  Step(app, WaitMode::Blocking, {ExecuteNote(61)});
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::go_calls);
  TEST_ASSERT_TRUE(MidiRadio::go_key == kKey);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::directs);
}

void TestMidiUnconfirmedCueUsesDirect() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  for (unsigned i{1}; i < controller::Preparation::kMaxAttempts; ++i) {
    MidiPolicy::now += controller::Preparation::kAckTimeout;
    Step(app, WaitMode::NonBlocking);
  }
  MidiPolicy::now += controller::Preparation::kAckTimeout;
  Step(app, WaitMode::Blocking);
  TEST_ASSERT_EQUAL_UINT32(
    controller::Preparation::kMaxAttempts,
    MidiRadio::prepares
  );
  Step(app, WaitMode::Blocking, {ExecuteNote(61)});
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::go_calls);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
  TEST_ASSERT_TRUE(controller::PresetFor(61) == MidiRadio::direct.update);
}

void TestMidiFailedCueUsesDirect() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  MidiRadio::reply =
    Reply{controller::kAthom, MidiRadio::id, CommandId::ResponseConflict, {}};
  Step(app, WaitMode::Blocking);
  Step(app, WaitMode::Blocking, {ExecuteNote(61)});
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::go_calls);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
  TEST_ASSERT_TRUE(controller::PresetFor(61) == MidiRadio::direct.update);
}

void TestMidiGoEnablesAndDisablesMicSync() {
  auto& app{NewApplication()};
  PrepareReady(app, 64);
  Step(app, WaitMode::Blocking, {ExecuteNote(64), kLoud});
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::go_calls);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
  TEST_ASSERT_TRUE(
    MidiRadio::direct.update == controller::BrightnessUpdate(16383)
  );

  PrepareReady(app, 66);
  Step(app, WaitMode::Blocking, {kQuiet, ExecuteNote(66), kLoud});
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::go_calls);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
}

void TestMidiFailedGoConsumesKeyWithoutFallback() {
  for (const auto error : {SendError::Retryable, SendError::Fault}) {
    auto& app{NewApplication()};
    PrepareReady(app, 64);
    MidiRadio::next_error = error;
    Step(app, WaitMode::Blocking, {ExecuteNote(64), kLoud});
    Step(app, WaitMode::Blocking, {kQuiet});
    TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::go_calls);
    TEST_ASSERT_TRUE(MidiRadio::go_key == kKey);
    TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::directs);

    // Only a new user trigger may request another send.
    Step(app, WaitMode::Blocking, {ExecuteNote(64)});
    TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::go_calls);
    TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
  }
}

void TestMidiFailedDirectDisablesMicSync() {
  for (const auto error : {SendError::Retryable, SendError::Fault}) {
    auto& app{NewApplication()};
    Step(app, WaitMode::Blocking, {ExecuteNote(64)});
    MidiRadio::next_error = error;
    Step(app, WaitMode::Blocking, {kLoud, ExecuteNote(64), kQuiet});
    Step(app, WaitMode::Blocking, {kLoud});
    TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::directs);
    TEST_ASSERT_TRUE(controller::PresetFor(64) == MidiRadio::direct.update);
    TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::go_calls);
  }
}

void TestMidiPrepareTimeoutsWithoutInput() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  for (unsigned attempt{1}; attempt <= 3; ++attempt) {
    Step(app, WaitMode::OneTick);
    TEST_ASSERT_EQUAL_UINT32(attempt, MidiRadio::prepares);
    TEST_ASSERT_TRUE(MidiRadio::prepare.key == kKey);
    MidiPolicy::now += controller::Preparation::kAckTimeout;
    Step(app, attempt == 3 ? WaitMode::Blocking : WaitMode::NonBlocking);
  }
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  TEST_ASSERT_EQUAL_UINT32(4, MidiRadio::prepares);
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::prepare.key.cue_id);
}

void TestMidiPrepareSendErrors() {
  auto& app{NewApplication()};
  MidiRadio::next_error = SendError::Retryable;
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  MidiRadio::next_error = SendError::Fault;
  Step(app, WaitMode::Blocking);
  Step(app, WaitMode::Blocking);
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::prepares);
  TEST_ASSERT_TRUE(MidiRadio::prepare.key == kKey);
}

void TestMidiInvalidPrepareStopsRetries() {
  auto& app{NewApplication()};
  MidiRadio::next_error = SendError::Invalid;
  Step(app, WaitMode::Blocking, {PrepareNote(61)});
  MidiPolicy::now += controller::Preparation::kAckTimeout;
  Step(app, WaitMode::Blocking);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::prepares);
  Step(app, WaitMode::NonBlocking, {PrepareNote(62)});
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::prepares);
}

void TestMidiNegativeAckAllowsNewPrepare() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  MidiRadio::reply =
    Reply{controller::kAthom, MidiRadio::id, CommandId::ResponseConflict, {}};
  Step(app, WaitMode::Blocking);
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::prepare.key.cue_id);
}

void TestMidiBrightnessPreservesPrepare() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {ExecuteNote(64), PrepareNote(65)});
  const auto id{MidiRadio::id};
  MidiRadio::next_error = SendError::Retryable;
  Step(app, WaitMode::OneTick, {kLoud});
  TEST_ASSERT_TRUE(
    MidiRadio::direct.update == controller::BrightnessUpdate(16383)
  );
  MidiRadio::reply = Reply{controller::kAthom, id, CommandId::ResponseOk, {}};
  MidiPolicy::now += controller::Preparation::kAckTimeout;
  Step(app, WaitMode::Blocking, {kQuiet});
  Step(app, WaitMode::Blocking, {PrepareNote(65)});
  TEST_ASSERT_EQUAL_UINT32(3, MidiRadio::directs);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::prepares);
}

void TestMidiBrightnessFaultStopsPrepare() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {ExecuteNote(64), PrepareNote(60)});
  MidiRadio::next_error = SendError::Fault;
  Step(app, WaitMode::Blocking, {kLoud});
  MidiPolicy::now += controller::Preparation::kAckTimeout;
  Step(app, WaitMode::Blocking);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::prepares);
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::directs);
}

void TestMidiBatchLimitStillPollsCue() {
  auto& app{NewApplication()};
  Step(app, WaitMode::NonBlocking, {PrepareNote(61)});
  MidiPolicy::now += controller::Preparation::kAckTimeout;
  std::array<Packet, 33> packets{};
  packets.back() = ExecuteNote(60);
  MidiInput::pending = packets;
  TEST_ASSERT_TRUE(app.Process() == WaitMode::NonBlocking);
  TEST_ASSERT_EQUAL_UINT32(1, MidiInput::pending.size());
  TEST_ASSERT_EQUAL_UINT32(2, MidiRadio::prepares);
  TEST_ASSERT_EQUAL_UINT32(0, MidiRadio::directs);
  TEST_ASSERT_TRUE(app.Process() == WaitMode::Blocking);
  TEST_ASSERT_EQUAL_UINT32(1, MidiRadio::directs);
}

void TestMidiFullBatchOverridesBlockingWait() {
  auto& app{NewApplication()};
  std::array<Packet, 32> ignored{};
  MidiInput::pending = ignored;
  TEST_ASSERT_TRUE(app.Process() == WaitMode::NonBlocking);
  TEST_ASSERT_TRUE(MidiInput::pending.empty());
  Step(app, WaitMode::Blocking);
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
  const auto direct{Link::Send(kOther, 0, kPrepare.update)};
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
  constexpr std::array<std::uint8_t, 13>
    kDirect{2, 2, 3, 4, 5, 7, 0, 1, 0x01, 1, 0, 7, 0};
  const auto decoded{controller::DecodeDirect(kDirect)};
  TEST_ASSERT_TRUE(decoded && decoded->address == kOther);
  const control::Instruction expected{control::MakeTimeline({{.to = 7}})};
  TEST_ASSERT_TRUE(
    decoded->update.instruction(light::Parameter::Red) == expected
  );
  for (std::size_t n{}; n < kDirect.size(); ++n) {
    TEST_ASSERT_FALSE(
      controller::DecodeDirect(std::span{kDirect}.first(n)).has_value()
    );
  }
  std::array<std::uint8_t, kDirect.size() + 1> extra{};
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
  RUN_TEST(TestRadioPacketLimitsAndInvalidCommands);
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
  RUN_TEST(TestMidiIgnoresUnrelatedMessages);
  RUN_TEST(TestMidiPresetAndPitchBendTimelines);
  RUN_TEST(TestMidiDirectWithoutSession);
  RUN_TEST(TestMidiCoalescesPitchBendIncludingZero);
  RUN_TEST(TestMidiExecutionDiscardsPendingBrightness);
  RUN_TEST(TestMidiPrepareDeduplicatesPendingAndReady);
  RUN_TEST(TestMidiReplacesPendingPrepareAndIgnoresOldAck);
  RUN_TEST(TestMidiExecuteCancelsPendingRetry);
  RUN_TEST(TestMidiReadyCueUsesGoOnce);
  RUN_TEST(TestMidiQueuedAckAllowsGoForReplacement);
  RUN_TEST(TestMidiDifferentNoteDiscardsReadyCue);
  RUN_TEST(TestMidiUnknownNotePreservesReadyCue);
  RUN_TEST(TestMidiUnconfirmedCueUsesDirect);
  RUN_TEST(TestMidiFailedCueUsesDirect);
  RUN_TEST(TestMidiGoEnablesAndDisablesMicSync);
  RUN_TEST(TestMidiFailedGoConsumesKeyWithoutFallback);
  RUN_TEST(TestMidiFailedDirectDisablesMicSync);
  RUN_TEST(TestMidiPrepareTimeoutsWithoutInput);
  RUN_TEST(TestMidiPrepareSendErrors);
  RUN_TEST(TestMidiInvalidPrepareStopsRetries);
  RUN_TEST(TestMidiNegativeAckAllowsNewPrepare);
  RUN_TEST(TestMidiBrightnessPreservesPrepare);
  RUN_TEST(TestMidiBrightnessFaultStopsPrepare);
  RUN_TEST(TestMidiBatchLimitStillPollsCue);
  RUN_TEST(TestMidiFullBatchOverridesBlockingWait);
  RUN_TEST(TestPrepareRetryPreservesDirectPeer);
  RUN_TEST(TestDirectPayloadValidation);
  return UNITY_END();
}

}  // namespace tests
