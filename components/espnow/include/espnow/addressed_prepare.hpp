#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "espnow/types.hpp"
#include "protocol/prepare.hpp"

namespace espnow {

struct AddressedPrepare {
  static constexpr auto kCommandId{protocol::CommandId::AddressedPrepare};
  static constexpr std::size_t kMaxPayloadLength{
    kMacAddressLength + protocol::Prepare::kMaxPayloadLength
  };

  MacAddress target{};
  protocol::Prepare prepare{};

  constexpr bool operator==(const AddressedPrepare&) const = default;

  [[nodiscard]] constexpr std::size_t Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    if (!IsUnicast(target) || bytes.size() < kMacAddressLength) {
      return 0;
    }
    const auto size{prepare.Encode(bytes.subspan<kMacAddressLength>())};
    if (!size) {
      return 0;
    }
    std::ranges::copy(target, bytes.begin());
    return kMacAddressLength + size;
  }

  // Check only the envelope before queueing. Only the target may reply,
  // even when the inner Prepare is malformed.
  [[nodiscard]] static constexpr bool IsFor(
    const MacAddress& destination, PayloadView bytes, const MacAddress& local
  ) noexcept {
    return destination == kBroadcastMac && IsUnicast(local) &&
           bytes.size() >= kMacAddressLength &&
           std::ranges::equal(bytes.first<kMacAddressLength>(), local);
  }

  [[nodiscard]] static constexpr std::optional<AddressedPrepare> Decode(
    PayloadView bytes
  ) noexcept {
    if (bytes.size() < kMacAddressLength) {
      return std::nullopt;
    }
    MacAddress target{};
    std::ranges::copy(bytes.first<kMacAddressLength>(), target.begin());
    if (!IsUnicast(target)) {
      return std::nullopt;
    }
    const auto prepare{protocol::Prepare::Decode(bytes.subspan<kMacAddressLength>())};
    if (!prepare) {
      return std::nullopt;
    }
    return AddressedPrepare{target, *prepare};
  }
};

}  // namespace espnow
