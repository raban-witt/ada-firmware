#pragma once

#include <array>
#include <cstdint>

#include "protocol/header.hpp"
#include "timing/time.hpp"

namespace controller {

using Address = std::array<std::uint8_t, 6>;

struct Reply {
  Address source;
  protocol::PacketId packet_id;
  protocol::CommandId status;
  timing::LocalTime received_at;
};

}  // namespace controller
