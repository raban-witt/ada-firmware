#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

#include <unity.h>

#include "controller/cue_payload.hpp"
#include "controller/serial.hpp"
#include "controller/tx_trace.hpp"
#include "protocol/go.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using namespace controller::serial;

// Keep maximum-size buffers off the target test stack.
Reader reader;
std::array<std::uint8_t, MaxFrameSize(kMaxPayload)> wire{};
std::array<std::uint8_t, kMaxPayload> payload{};

constexpr std::array<std::uint8_t, 19> kGo{
  3, 6, 0x78, 7, 0x34, 0x12, 0xFF, 0xFF, 0xFF, 0xFF,
  1, 1, 6, 0x80, 0x56, 0x85, 0x9C, 0x19, 0
};

void TestCrc32Reference() {
  constexpr std::array<std::uint8_t, 9> digits{
    '1', '2', '3', '4', '5', '6', '7', '8', '9'
  };
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, Crc32(digits));
  TEST_ASSERT_EQUAL_HEX32(0, Crc32({}));
}

void TestBinaryGoLayout() {
  constexpr protocol::Go go{{0xFFFFFFFFu, 0x80000000u}};
  std::array<std::uint8_t, 8> key{};
  TEST_ASSERT_EQUAL_UINT32(8, go.Encode(key));
  const auto size{Encode(wire, {6, 0x12340078, key})};
  TEST_ASSERT_EQUAL_UINT32(kGo.size(), size);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(kGo.data(), wire.data(), size);
  for (auto byte : std::span{kGo}.first(kGo.size() - 1)) {
    TEST_ASSERT_FALSE(reader.Push(byte).has_value());
  }
  const auto frame{reader.Push(0)};
  TEST_ASSERT_TRUE(frame && frame->opcode == 6 && frame->id == 0x12340078);
  TEST_ASSERT_TRUE(protocol::Go::Decode(frame->payload) == go);
}

void TestCobsBoundaries() {
  for (auto value : {0, 0xFF}) {
    payload.fill(value);
    for (auto n : {0, 1, 248, 249, 250, 253, 254, 255, 508, 4096}) {
      const auto data{std::span{payload}.first(n)};
      const auto size{Encode(wire, {1, 0xFFFFFFFFu, data})};
      TEST_ASSERT_TRUE(size > 0 && size <= MaxFrameSize(n));
      TEST_ASSERT_EQUAL_UINT32(0, wire[size - 1]);
      const auto frame{Decode(std::span{wire}.first(size - 1))};
      TEST_ASSERT_TRUE(frame && std::ranges::equal(frame->payload, data));
    }
  }
}

void TestCorruptionIsDiscarded() {
  for (std::size_t i{}; i < kGo.size() - 1; ++i) {
    auto packet{kGo};
    packet[i] ^= 0x40;
    for (auto byte : packet) {
      TEST_ASSERT_FALSE(reader.Push(byte).has_value());
    }
  }
}

void TestReaderResynchronizes() {
  for (auto byte : {0, 0, 4, 1, 0, 255, 1, 2, 0}) {
    TEST_ASSERT_FALSE(reader.Push(byte).has_value());
  }
  for (std::size_t i{}; i < wire.size(); ++i) {
    TEST_ASSERT_FALSE(reader.Push(1).has_value());
  }
  for (auto byte : kGo) {
    TEST_ASSERT_FALSE(reader.Push(byte).has_value());
  }
  for (int i{}; i < 2; ++i) {
    for (auto byte : kGo) {
      TEST_ASSERT_TRUE(reader.Push(byte).has_value() == (byte == 0));
    }
  }
}

std::array<controller::CueEntry, controller::kMaxCueEntries> entries{};

void TestCuePayloadRequiresExactCountAndLength() {
  constexpr std::array<std::uint8_t, 11> cue{1, 2, 0, 0, 0, 0, 1, 1, 0, 7, 0};
  for (std::size_t n{}; n < cue.size(); ++n) {
    TEST_ASSERT_TRUE(controller::DecodeCuePayload(
      std::span{cue}.first(n), entries
    ).empty());
  }
  TEST_ASSERT_TRUE(controller::DecodeCuePayload(cue, {}).empty());
  for (auto count : {0, 2, 65}) {
    auto invalid{cue};
    invalid[0] = count;
    TEST_ASSERT_TRUE(controller::DecodeCuePayload(invalid, entries).empty());
  }
  auto invalid{cue};
  invalid[8] = 0x80;
  TEST_ASSERT_TRUE(controller::DecodeCuePayload(invalid, entries).empty());
  std::ranges::copy(cue, payload.begin());
  TEST_ASSERT_TRUE(controller::DecodeCuePayload(payload, entries).empty());
  TEST_ASSERT_EQUAL_UINT32(1, controller::DecodeCuePayload(cue, entries).size());
}

void TestMaximumCueThroughUsb() {
  light::Update update;
  update.FromTo(light::Parameter::All, {}, {.red = 42}, 123, animation::Easing::Linear);
  std::size_t offset{1};
  payload[0] = entries.size();
  for (std::size_t i{}; i < entries.size(); ++i) {
    const espnow::MacAddress address{2, 0, 0, 0, 0, static_cast<std::uint8_t>(i)};
    std::ranges::copy(address, payload.begin() + offset);
    offset += address.size();
    offset += protocol::EncodeLightUpdate(std::span{payload}.subspan(offset), update);
  }
  TEST_ASSERT_EQUAL_UINT32(3969, offset);
  const auto size{Encode(wire, {11, 42, std::span{payload}.first(offset)})};
  TEST_ASSERT_TRUE(size > 0);
  for (auto byte : std::span{wire}.first(size - 1)) {
    TEST_ASSERT_FALSE(reader.Push(byte).has_value());
  }
  const auto frame{reader.Push(0)};
  TEST_ASSERT_TRUE(frame.has_value());
  const auto decoded{controller::DecodeCuePayload(frame->payload, entries)};
  TEST_ASSERT_EQUAL_UINT32(64, decoded.size());
  for (std::size_t i{}; i < decoded.size(); ++i) {
    TEST_ASSERT_TRUE(decoded[i].address.back() == i && decoded[i].update == update);
  }
}

void TestEncoderBounds() {
  std::array<std::uint8_t, MaxFrameSize(0) - 1> small{};
  const auto before{small};
  TEST_ASSERT_EQUAL_UINT32(0, Encode(small, {1, 0, {}}));
  TEST_ASSERT_TRUE(small == before);
  TEST_ASSERT_EQUAL_UINT32(0, Encode(small, {1, 0, wire}));
}

using controller::TxTrace;
using Operation = TxTrace::Operation;
using Result = TxTrace::Result;
constexpr std::array<std::uint8_t, 1> kStart{1}, kStop{2};
constexpr std::array<std::uint8_t, 2> kFirst{3, 0};
constexpr espnow::MacAddress kPeer{2, 1, 2, 3, 4, 5};
TxTrace trace;

void TestTraceSnapshot() {
  using namespace std::chrono_literals;
  TEST_ASSERT_TRUE(trace.Handle(kStart, payload) == 0);
  const auto t{timing::Now()};
  const auto packet{protocol::EncodeHeader({0x1234, 0, protocol::CommandId::Prepare})};
  trace.Record(Operation::Send, Result::Failed, kPeer,
               {t, t + 10us, t + 38000us, t + 38500us, t + 37900us}, packet);
  TEST_ASSERT_FALSE(trace.Handle(kFirst, payload));
  TEST_ASSERT_TRUE(trace.Handle(kStop, payload) == 5);
  TEST_ASSERT_EQUAL_UINT32(1, payload[0]);
  TEST_ASSERT_TRUE(trace.Handle(kFirst, payload) == TxTrace::kRecordSize);
  constexpr std::array<std::uint8_t, 11> prefix{2, 2, 0x22, 0x34, 0x12, 2, 1, 2, 3, 4, 5};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(prefix.data(), payload.data(), prefix.size());
  TEST_ASSERT_EQUAL_UINT32(10, protocol::ReadUint32LE(payload, 15));
  TEST_ASSERT_EQUAL_UINT32(37900, protocol::ReadUint32LE(payload, 19));
  TEST_ASSERT_EQUAL_UINT32(37990, protocol::ReadUint32LE(payload, 23));
  TEST_ASSERT_EQUAL_UINT32(500, protocol::ReadUint32LE(payload, 27));
}

void TestTraceEarlyAndMissingCallbacks() {
  using namespace std::chrono_literals;
  const auto t{timing::Now()};
  TEST_ASSERT_TRUE(trace.Handle(kStart, payload) == 0);
  trace.Record(Operation::Send, Result::Ok, kPeer, {t, t + 5us, t + 6us, t + 7us, t + 3us});
  trace.Record(Operation::Send, Result::Timeout, kPeer, {t, t, t + 1s});
  trace.Record(Operation::Send, Result::Rejected, kPeer, {t, t + 2us});
  TEST_ASSERT_TRUE(trace.Handle(kStop, payload) == 5);
  TEST_ASSERT_TRUE(trace.Handle(kFirst, payload).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, protocol::ReadUint32LE(payload, 19));
  constexpr std::array<std::uint8_t, 2> second{3, 1}, third{3, 2};
  TEST_ASSERT_TRUE(trace.Handle(second, payload).has_value());
  TEST_ASSERT_EQUAL_UINT32(3, payload[1]);
  TEST_ASSERT_EQUAL_UINT32(0, protocol::ReadUint32LE(payload, 19));
  TEST_ASSERT_EQUAL_UINT32(1000000, protocol::ReadUint32LE(payload, 23));
  TEST_ASSERT_TRUE(trace.Handle(third, payload).has_value());
  TEST_ASSERT_EQUAL_UINT32(1, payload[1]);
}

void TestTraceBoundsAndReset() {
  const auto t{timing::Now()};
  TEST_ASSERT_TRUE(trace.Handle(kStart, payload) == 0);
  for (std::size_t i{}; i < TxTrace::kCapacity + 2; ++i) {
    trace.Record(Operation::Add, Result::Ok, kPeer, {t, t});
  }
  TEST_ASSERT_FALSE(trace.Handle({}, payload));
  TEST_ASSERT_FALSE(trace.Handle(kStop, {}));
  TEST_ASSERT_TRUE(trace.Handle(kStop, payload) == 5);
  TEST_ASSERT_EQUAL_UINT32(TxTrace::kCapacity, payload[0]);
  TEST_ASSERT_EQUAL_UINT32(2, protocol::ReadUint32LE(payload, 1));
  TEST_ASSERT_FALSE(trace.Handle(kFirst, {}));
  TEST_ASSERT_TRUE(trace.Handle(kStart, payload) == 0);
  TEST_ASSERT_TRUE(trace.Handle(kStop, payload) == 5);
  trace.Record(Operation::Remove, Result::Ok, kPeer, {t, t});
  TEST_ASSERT_FALSE(trace.Handle(kFirst, payload));
  TEST_ASSERT_TRUE(trace.Handle(kStop, payload) == 5);
  TEST_ASSERT_EQUAL_UINT32(0, payload[0]);
  TEST_ASSERT_EQUAL_UINT32(0, protocol::ReadUint32LE(payload, 1));
}

}  // namespace

int RunSerialTests() {
  UNITY_BEGIN();
  RUN_TEST(TestCrc32Reference);
  RUN_TEST(TestBinaryGoLayout);
  RUN_TEST(TestCobsBoundaries);
  RUN_TEST(TestCorruptionIsDiscarded);
  RUN_TEST(TestReaderResynchronizes);
  RUN_TEST(TestEncoderBounds);
  RUN_TEST(TestTraceSnapshot);
  RUN_TEST(TestTraceEarlyAndMissingCallbacks);
  RUN_TEST(TestTraceBoundsAndReset);
  RUN_TEST(TestCuePayloadRequiresExactCountAndLength);
  RUN_TEST(TestMaximumCueThroughUsb);
  return UNITY_END();
}

}  // namespace tests
