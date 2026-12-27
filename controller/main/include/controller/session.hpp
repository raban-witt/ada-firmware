#pragma once

#include <expected>

#include <esp_err.h>

#include "protocol/cue_key.hpp"

namespace controller {

[[nodiscard]] std::expected<protocol::SessionId, esp_err_t>
StartSession() noexcept;

}  // namespace controller
