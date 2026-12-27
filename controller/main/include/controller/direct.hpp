#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>

#include "espnow/types.hpp"
#include "protocol/light_update.hpp"

namespace controller {

struct Direct {
  espnow::MacAddress address;
  std::uint8_t group_id;
  light::Update update;
};

[[nodiscard]] constexpr bool IsValid(const Direct& command) noexcept {
  return light::IsValidMask(command.update.mask()) &&
         (command.address == espnow::kBroadcastMac ||
          (command.group_id == protocol::kNoGroup &&
           espnow::IsUnicast(command.address)));
}

[[nodiscard]] constexpr std::optional<Direct> DecodeDirect(
  std::span<const std::uint8_t> bytes
) noexcept {
  constexpr auto kPrefix{espnow::kMacAddressLength + 1};
  if (bytes.size() < kPrefix) {
    return {};
  }
  const auto light{protocol::LightUpdate::Decode(bytes.subspan(kPrefix))};
  if (!light) {
    return {};
  }
  Direct command{{}, bytes[espnow::kMacAddressLength], light->update};
  std::ranges::copy(bytes.first(espnow::kMacAddressLength), command.address.begin());
  if (!IsValid(command)) {
    return {};
  }
  return command;
}

}  // namespace controller
