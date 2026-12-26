#pragma once

#include <optional>

#include "light/update.hpp"
#include "protocol/cue_key.hpp"

namespace receiver {

enum class PrepareResult {
  Stored,
  Duplicate,
  Conflict
};

class CueSlot {
 public:
  [[nodiscard]] constexpr PrepareResult
  Prepare(protocol::CueKey key, const light::Update& update) noexcept {
    if (!protocol::IsValid(key) || !light::IsValidMask(update.Mask()) ||
        key < last_accepted_key_) {
      return PrepareResult::Conflict;
    }
    if (key == last_accepted_key_) {
      return prepared_update_ && *prepared_update_ == update
               ? PrepareResult::Duplicate
               : PrepareResult::Conflict;
    }

    last_accepted_key_ = key;
    prepared_update_ = update;
    return PrepareResult::Stored;
  }

  [[nodiscard]] constexpr const light::Update* Find(
    protocol::CueKey key
  ) const noexcept {
    if (key != last_accepted_key_ || !prepared_update_) {
      return nullptr;
    }

    return &*prepared_update_;
  }

  // Keep the high-water mark so a late retry cannot rearm a consumed cue.
  constexpr void Consume(protocol::CueKey key) noexcept {
    if (key == last_accepted_key_) {
      prepared_update_.reset();
    }
  }

 private:
  protocol::CueKey last_accepted_key_{};
  std::optional<light::Update> prepared_update_;
};

}  // namespace receiver
