#pragma once

#include <algorithm>
#include <cstdint>
#include <span>

#include "controller/cue.hpp"
#include "espnow/types.hpp"
#include "protocol/update.hpp"

namespace controller {

// An empty span signals a malformed payload. Cue::Begin checks addresses,
// duplicates and session state before taking ownership of the entries.
// On failure, discard the partially decoded entries.
[[nodiscard]] inline std::span<const CueEntry> DecodeCuePayload(
  std::span<const std::uint8_t> bytes,
  std::span<CueEntry> storage
) noexcept {
  if (bytes.empty() || !bytes.front() || bytes.front() > kMaxCueEntries ||
      bytes.front() > storage.size()) {
    return {};
  }

  auto entries{storage.first(bytes.front())};
  bytes = bytes.subspan<1>();

  for (auto& entry : entries) {
    if (bytes.size() < espnow::kMacAddressLength) {
      return {};
    }
    std::ranges::copy(
      bytes.first<espnow::kMacAddressLength>(),
      entry.address.begin()
    );

    bytes = bytes.subspan<espnow::kMacAddressLength>();
    const auto consumed{
      protocol::UpdateCodec::DecodePrefixInto(bytes, entry.update)
    };

    if (!consumed) {
      return {};
    }

    bytes = bytes.subspan(*consumed);
  }

  if (!bytes.empty()) {
    return {};
  }

  return entries;
}

}  // namespace controller
