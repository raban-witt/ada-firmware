#pragma once

#include "espnow/types.hpp"
#include "protocol/header.hpp"
#include "timing/time.hpp"

namespace controller {

struct Reply {
  espnow::MacAddress source;
  protocol::PacketId packet_id;
  protocol::CommandId status;
  timing::LocalTime received_at;
};

}  // namespace controller
