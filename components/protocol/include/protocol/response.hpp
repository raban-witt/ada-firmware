#pragma once

#include "protocol/header.hpp"

#include <cassert>

namespace protocol {

[[nodiscard]] constexpr Header EncodeResponse(PacketId request_id,
                                              CommandId status) noexcept {
  assert(IsResponse(status));
  return EncodeHeader({
      .packet_id = request_id,
      .group_id = kNoGroup,
      .command_id = status,
  });
}

static_assert(EncodeResponse(0xABCD, CommandId::RESPONSE_OK) ==
              Header{0xCD, 0xAB, 0, 0xF0});

} // namespace protocol
