#include "control/profile.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>

#include "control/bitmask.hpp"
#include "control/operation.hpp"
#include "control/parameter_descriptor.hpp"

namespace tests {
namespace {

using control::Operation;

enum class Channel : std::uint8_t { None = 0, A = 1, B = 2, All = 3 };
enum Unscoped : unsigned { None, All };
enum class Signed : int { None, All };
enum class Boolean : bool { None, All };
enum class Character : char16_t { None, All };
enum class MissingNone : unsigned { All };
enum class MissingAll : unsigned { None };

static_assert(control::Bitmask<Channel>);
static_assert(control::Bitmask<Operation>);
static_assert(!control::Bitmask<int>);
static_assert(!control::Bitmask<Unscoped>);
static_assert(!control::Bitmask<Signed>);
static_assert(!control::Bitmask<Boolean>);
static_assert(!control::Bitmask<Character>);
static_assert(!control::Bitmask<MissingNone>);
static_assert(!control::Bitmask<MissingAll>);

struct Values {
  std::uint16_t a{};
  std::uint16_t b{};
};

struct NonCopyable {
  NonCopyable() = default;
  NonCopyable(const NonCopyable&) = delete;
};

struct NoDefault {
  NoDefault() = delete;
};

static_assert(control::State<Values>);
static_assert(control::State<NonCopyable>);
static_assert(!control::State<int>);
static_assert(!control::State<NoDefault>);

using Entry = control::ParameterDescriptor<Channel, Values>;
static_assert(std::same_as<decltype(Entry::parameter), Channel>);
static_assert(std::same_as<decltype(Entry::member), std::uint16_t Values::*>);

struct Types {
  using Parameter = Channel;
  using State = Values;
};

// A profile need not expose a Descriptor alias.
struct Pair : Types {
  static constexpr std::array kParameters{
    Entry{Channel::A, &Values::a, Operation::Set},
    Entry{Channel::B, &Values::b, Operation::Set},
  };
};

struct MutableTable : Types {
  static inline auto kParameters = Pair::kParameters;
};

struct WrongElement : Types {
  static constexpr std::array kParameters{Channel::A, Channel::B};
};

struct OtherState : Pair {
  using State = NonCopyable;
};

static_assert(control::Profile<Pair>);
static_assert(!control::Profile<Types>);
static_assert(!control::Profile<MutableTable>);
static_assert(!control::Profile<WrongElement>);
static_assert(!control::Profile<OtherState>);

// Keep the structure valid and vary only the table contents.
template <Entry First, Entry Second>
struct ModifiedPair : Types {
  static constexpr std::array kParameters{First, Second};
};

constexpr auto kA = Pair::kParameters[0];
constexpr auto kB = Pair::kParameters[1];

static_assert(kA.Supports(Operation::Set));
static_assert(!kA.Supports(Operation::None));
static_assert(!kA.Supports(Operation::Set | Operation::Fade));

using MissingOperations = ModifiedPair<Entry{Channel::A, &Values::a}, kB>;
constexpr auto kUnknown = static_cast<Operation>(0x80);
using UnknownOperations =
  ModifiedPair<Entry{Channel::A, &Values::a, Operation::Set | kUnknown}, kB>;

static_assert(!control::Profile<MissingOperations>);
static_assert(!control::Profile<UnknownOperations>);

using SwappedBits = ModifiedPair<
  Entry{Channel::B, &Values::a, Operation::Set},
  Entry{Channel::A, &Values::b, Operation::Set}>;
using CombinedBits =
  ModifiedPair<kA, Entry{Channel::All, &Values::b, Operation::Set}>;
using NullMember = ModifiedPair<Entry{Channel::A, nullptr, Operation::Set}, kB>;
using RepeatedMember =
  ModifiedPair<kA, Entry{Channel::B, &Values::a, Operation::Set}>;

static_assert(!control::Profile<SwappedBits>);
static_assert(!control::Profile<CombinedBits>);
static_assert(!control::Profile<NullMember>);
static_assert(!control::Profile<RepeatedMember>);

// Use distinct fields even for the first profile beyond the D1 limit.
struct Bank {
  std::uint16_t a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q;
};

constexpr std::array kFields{
  &Bank::a, &Bank::b, &Bank::c, &Bank::d, &Bank::e, &Bank::f,
  &Bank::g, &Bank::h, &Bank::i, &Bank::j, &Bank::k, &Bank::l,
  &Bank::m, &Bank::n, &Bank::o, &Bank::p, &Bank::q,
};

template <typename Mask, std::size_t N, Mask AllBits, Mask Empty = 0>
struct BankProfile {
  enum class Parameter : Mask { None = Empty, All = AllBits };
  using State = Bank;

  static constexpr auto kParameters = [] {
    std::array<control::ParameterDescriptor<Parameter, State>, N> table{};
    for (std::size_t i{}; i < N; ++i) {
      const auto bit = static_cast<Parameter>(std::uint32_t{1} << i);
      table[i] = {bit, kFields[i], Operation::Set};
    }
    return table;
  }();
};

using FullBank = BankProfile<std::uint16_t, 16, 0xffff>;

struct DistantDuplicate : FullBank {
  static constexpr auto kParameters = [] {
    auto table = FullBank::kParameters;
    table.back().member = table.front().member;
    return table;
  }();
};

static_assert(!control::Profile<BankProfile<std::uint8_t, 0, 0>>);
static_assert(control::Profile<BankProfile<std::uint8_t, 1, 1>>);
static_assert(control::Profile<BankProfile<std::uint8_t, 8, 0xff>>);
static_assert(!control::Profile<BankProfile<std::uint8_t, 9, 0xff>>);
static_assert(control::Profile<FullBank>);
static_assert(!control::Profile<DistantDuplicate>);
static_assert(!control::Profile<BankProfile<std::uint32_t, 17, 0x1ffff>>);

// Nonzero None, missing bit in All, extra bit in All.
static_assert(!control::Profile<BankProfile<std::uint8_t, 2, 3, 1>>);
static_assert(!control::Profile<BankProfile<std::uint8_t, 2, 1>>);
static_assert(!control::Profile<BankProfile<std::uint8_t, 2, 7>>);

}  // namespace
}  // namespace tests
