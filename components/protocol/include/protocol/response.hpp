#pragma once

#include <cassert>

#include "protocol/header.hpp"

namespace protocol {

[[nodiscard]] constexpr Header
EncodeResponse(PacketId request_id, CommandId status) noexcept {
  assert(IsResponse(status));
  return EncodeHeader({
    .packet_id = request_id,
    .group_id = kNoGroup,
    .command_id = status,
  });
}

}  // namespace protocol
