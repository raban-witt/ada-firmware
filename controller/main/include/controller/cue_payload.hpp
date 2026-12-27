#pragma once

#include <algorithm>
#include <cstdint>
#include <span>

#include "controller/cue.hpp"
#include "protocol/light_update.hpp"

namespace controller {

// An empty span signals a malformed payload. Cue::Begin checks addresses,
// duplicates and session state before taking ownership of the entries.
[[nodiscard]] inline std::span<const CueEntry> DecodeCuePayload(
  std::span<const std::uint8_t> bytes, std::span<CueEntry> storage
) noexcept {
  if (bytes.empty() || !bytes.front() || bytes.front() > kMaxCueEntries ||
      bytes.front() > storage.size()) {
    return {};
  }
  auto entries{storage.first(bytes.front())};
  bytes = bytes.subspan(1);
  for (auto& entry : entries) {
    if (bytes.size() < entry.address.size()) {
      return {};
    }
    std::ranges::copy(bytes.first(entry.address.size()), entry.address.begin());
    bytes = bytes.subspan(entry.address.size());
    const auto decoded{protocol::DecodeLightUpdate(bytes)};
    if (!decoded) {
      return {};
    }
    entry.update = decoded->update;
    bytes = bytes.subspan(decoded->consumed);
  }
  if (!bytes.empty()) {
    return {};
  }
  return entries;
}

}  // namespace controller
