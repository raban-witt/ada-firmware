#pragma once

#include <cassert>
#include <expected>
#include <optional>

#include "light/parameter.hpp"
#include "light/update.hpp"
#include "protocol/cue_key.hpp"

namespace receiver {

enum class PrepareResult {
  Stored,
  Duplicate,
  Conflict
};

enum class GoError {
  Unknown,
  Consumed,
  OutputFull
};

class CueSlot {
 public:
  [[nodiscard]] constexpr PrepareResult
  Prepare(protocol::CueKey key, const light::Update& update) noexcept {
    assert(key.IsValid());
    assert(update.mask() != light::Parameter::None);

    if (key < last_accepted_key_) {
      return PrepareResult::Conflict;
    }
    if (key == last_accepted_key_) {
      return prepared_update_ == update ? PrepareResult::Duplicate
                                        : PrepareResult::Conflict;
    }

    last_accepted_key_ = key;
    prepared_update_ = update;
    return PrepareResult::Stored;
  }

  [[nodiscard]] constexpr std::expected<const light::Update*, GoError> Find(
    protocol::CueKey key
  ) const noexcept {
    assert(key.IsValid());

    if (key != last_accepted_key_) {
      return std::unexpected{GoError::Unknown};
    }

    if (!prepared_update_) {
      return std::unexpected{GoError::Consumed};
    }

    return &*prepared_update_;
  }

  // Keep the high-water mark so a late retry cannot rearm a consumed cue.
  constexpr void Consume() noexcept {
    assert(prepared_update_.has_value());
    prepared_update_.reset();
  }

 private:
  protocol::CueKey last_accepted_key_{};
  std::optional<light::Update> prepared_update_;
};

// Keep a prepared cue available for the second broadcast if the queue is full.
template <typename Submit>
[[nodiscard]] constexpr std::expected<void, GoError>
DispatchGo(CueSlot& slot, protocol::CueKey key, Submit submit) {
  const auto update{slot.Find(key)};
  if (!update) {
    return std::unexpected{update.error()};
  }
  if (!submit(**update)) {
    return std::unexpected{GoError::OutputFull};
  }
  slot.Consume();
  return {};
}

}  // namespace receiver
