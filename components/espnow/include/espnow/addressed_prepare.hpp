#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "espnow/types.hpp"
#include "light/update.hpp"
#include "protocol/cue_key.hpp"
#include "protocol/header.hpp"
#include "protocol/prepare.hpp"
#include "protocol/update.hpp"

namespace espnow {

struct AddressedPrepare {
  static constexpr auto kCommandId{protocol::CommandId::Prepare};

  MacAddress target{};
  protocol::Prepare prepare{};

  constexpr bool operator==(const AddressedPrepare&) const = default;

  [[nodiscard]] static constexpr bool Fits(
    const light::Update& update
  ) noexcept {
    constexpr auto overhead{
      protocol::Header::kLength + kMacAddressLength + protocol::CueKey::kLength
    };
    static_assert(overhead < kMaxPayloadSize);

    const auto length{protocol::UpdateCodec::EncodedLength(update)};
    return length != 0 && length <= kMaxPayloadSize - overhead;
  }

  [[nodiscard]] constexpr std::optional<std::size_t> Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    if (!IsUnicast(target) || bytes.size() < kMacAddressLength) {
      return std::nullopt;
    }

    const auto size{prepare.Encode(bytes.subspan<kMacAddressLength>())};

    if (!size) {
      return std::nullopt;
    }

    std::ranges::copy(target, bytes.begin());
    return kMacAddressLength + *size;
  }

  // Check only the envelope before queueing. Only the target may reply,
  // even when the inner Prepare is malformed.
  [[nodiscard]] static constexpr bool IsFor(
    MacAddressView destination,
    PayloadView bytes,
    const MacAddress& local
  ) noexcept {
    return bytes.size() >= kMacAddressLength &&
           std::ranges::equal(bytes.first<kMacAddressLength>(), local) &&
           std::ranges::equal(destination, kBroadcastMac) && IsUnicast(local);
  }

  [[nodiscard]] static constexpr bool
  DecodeInto(PayloadView bytes, AddressedPrepare& result) noexcept {
    if (bytes.size() < kMacAddressLength) {
      return false;
    }

    std::ranges::copy(bytes.first<kMacAddressLength>(), result.target.begin());

    if (!IsUnicast(result.target)) {
      return false;
    }

    return protocol::Prepare::DecodeInto(
      bytes.subspan<kMacAddressLength>(),
      result.prepare
    );
  }
};

}  // namespace espnow
