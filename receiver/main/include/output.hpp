#pragma once

#include <esp_err.h>

#include "protocol/light_command.hpp"
#include "timing/time.hpp"

namespace output {

struct ReceivedCommand {
  protocol::LightCommand command;
  timing::LocalTime received_at;
};

[[nodiscard]] esp_err_t Init() noexcept;

[[nodiscard]] esp_err_t Start();

[[nodiscard]] bool Submit(const ReceivedCommand& command) noexcept;

}  // namespace output
