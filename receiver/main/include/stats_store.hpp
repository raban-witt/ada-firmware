#pragma once

#include <freertos/FreeRTOS.h>

#include "stats.hpp"

namespace receiver {

enum class StatsAction { Read, BeginRssiWindow };

class StatsStore {
 public:
  StatsStore() = delete;

  // Only update counters under the lock. Never call drivers or format JSON here.
  template <typename F>
  static void Update(F update) noexcept {
    portENTER_CRITICAL(&lock_);
    update(stats_);
    portEXIT_CRITICAL(&lock_);
  }

  [[nodiscard]] static Stats Snapshot(StatsAction action) noexcept {
    portENTER_CRITICAL(&lock_);
    if (action == StatsAction::BeginRssiWindow) {
      BeginRssiWindow(stats_.prepare);
    }
    const auto snapshot{stats_};
    portEXIT_CRITICAL(&lock_);
    return snapshot;
  }

 private:
  inline static portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
  inline static Stats stats_{};
};

}  // namespace receiver
