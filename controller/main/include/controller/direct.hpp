#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>

#include "espnow/types.hpp"
#include "light/parameter.hpp"
#include "light/update.hpp"
#include "protocol/direct.hpp"
#include "protocol/header.hpp"

namespace controller {

struct Direct {
  espnow::MacAddress address;
  std::uint8_t group_id;
  light::Update update;
};

[[nodiscard]] constexpr bool IsValid(
  const espnow::MacAddress& address,
  std::uint8_t group_id,
  const light::Update& update
) noexcept {
  return light::IsValidMask(update.mask()) &&
         (address == espnow::kBroadcastMac ||
          (group_id == protocol::kNoGroup && espnow::IsUnicast(address)));
}

[[nodiscard]] constexpr std::optional<Direct> DecodeDirect(
  std::span<const std::uint8_t> bytes
) noexcept {
  constexpr auto kPrefix{espnow::kMacAddressLength + 1};
  if (bytes.size() < kPrefix) {
    return {};
  }

  Direct command{};
  command.group_id = bytes[espnow::kMacAddressLength];
  std::ranges::copy(
    bytes.first<espnow::kMacAddressLength>(),
    command.address.begin()
  );

  if (!protocol::Direct::DecodeInto(bytes.subspan<kPrefix>(), command.update)) {
    return {};
  }

  if (!IsValid(command.address, command.group_id, command.update)) {
    return {};
  }
  return command;
}

}  // namespace controller
