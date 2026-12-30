#pragma once

#include <cassert>
#include <concepts>
#include <cstdint>
#include <optional>
#include <variant>

#include "animation/easing_cache.hpp"
#include "control/live_mapping.hpp"

namespace control {

template <typename T>
concept SignalLookup = requires(const T& lookup, const SignalId id) {
  { lookup(id) } noexcept -> std::same_as<std::optional<SignalValue>>;
};

class ValueSource {
 public:
  constexpr ValueSource() noexcept = default;

  constexpr explicit ValueSource(std::uint16_t value) noexcept
      : source_{value} {}

  constexpr explicit ValueSource(const LiveMapping& mapping) noexcept
      : source_{mapping} {
    assert(mapping.IsValid());
  }

  [[nodiscard]] constexpr std::optional<std::uint16_t> ValueAt(
    const SignalLookup auto& lookup,
    animation::EasingCache& cache
  ) const noexcept {
    if (const auto* static_source{std::get_if<std::uint16_t>(&source_)}) {
      return *static_source;
    }

    const auto& live_mapping{std::get<LiveMapping>(source_)};
    const auto signal{lookup(live_mapping.signal_id)};
    if (!signal) {
      return std::nullopt;
    }

    return live_mapping.ValueAt(*signal, cache);
  }

  constexpr bool operator==(const ValueSource&) const = default;

 private:
  std::variant<std::uint16_t, LiveMapping> source_{};
};

}  // namespace control
