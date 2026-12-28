#pragma once

#include <cstdint>

#include "prepare_stats.hpp"
#include "protocol/cue_key.hpp"

namespace receiver {

struct GoStats {
  std::uint32_t received{};
  std::uint32_t queue_dropped{};
  std::uint32_t rejected{};
  std::uint32_t unknown{};
  std::uint32_t duplicates{};
  std::uint32_t output_full{};
  std::uint32_t submitted{};
  std::uint32_t applied{};
  std::uint32_t repeated_applications{};
  DurationStats processing{};
  DurationStats application{};
};

struct Stats {
  PrepareStats prepare{};
  GoStats go{};
};

constexpr void RecordGoError(GoStats& stats, GoError error) noexcept {
  switch (error) {
    case GoError::Unknown: ++stats.unknown; break;
    case GoError::Consumed: ++stats.duplicates; break;
    case GoError::OutputFull: ++stats.output_full; break;
  }
}

constexpr void RecordSubmission(GoStats& stats, timing::Duration elapsed) noexcept {
  ++stats.submitted;
  Record(stats.processing, elapsed);
}

// A single controller issues increasing keys. Direct updates never change this mark.
constexpr void RecordApplication(
  GoStats& stats, protocol::CueKey& last_applied,
  protocol::CueKey key, timing::Duration elapsed
) noexcept {
  ++stats.applied;
  if (key == last_applied) {
    ++stats.repeated_applications;
  }
  last_applied = key;
  Record(stats.application, elapsed);
}

}  // namespace receiver
