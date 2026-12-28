#pragma once

#include <optional>

#include <esp_err.h>

#include "light/update.hpp"
#include "protocol/cue_key.hpp"
#include "timing/time.hpp"

namespace output {

struct ReceivedUpdate {
  light::Update update;
  timing::LocalTime received_at;
  std::optional<protocol::CueKey> cue_key{};
};

[[nodiscard]] esp_err_t Init() noexcept;

[[nodiscard]] esp_err_t Start();

[[nodiscard]] bool Submit(const ReceivedUpdate& received) noexcept;

}  // namespace output
