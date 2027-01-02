#pragma once

#include <cassert>

#include "protocol/header.hpp"

namespace protocol {

[[nodiscard]] constexpr Header::Bytes
EncodeResponse(PacketId request_id, CommandId status) noexcept {
  assert(IsResponse(status));

  return Header{
    .packet_id = request_id,
    .group_id = kNoGroup,
    .command_id = status,
  }.Encode();
}

}  // namespace protocol
