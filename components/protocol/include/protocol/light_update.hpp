#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "light/update.hpp"
#include "protocol/serialization.hpp"

namespace protocol {
namespace detail {

// Wire order is independent of the engine's internal storage.
inline constexpr std::array kParameterOrder{
  light::Parameter::Red,
  light::Parameter::Green,
  light::Parameter::Blue,
  light::Parameter::White,
  light::Parameter::Temperature,
  light::Parameter::Brightness,
};

inline constexpr std::size_t kTransitionLength{2 + 2 + 4 + 1};

constexpr void EncodeTransition(
  std::span<std::uint8_t, kTransitionLength> bytes,
  const light::Transition& value
) noexcept {
  WriteUint16LE(bytes, 0, value.from.value_or(0));
  WriteUint16LE(bytes, 2, value.to);
  WriteUint32LE(bytes, 4, value.duration);
  bytes[8] = std::to_underlying(value.easing);
}

[[nodiscard]] constexpr std::optional<light::Transition> DecodeTransition(
  std::span<const std::uint8_t, kTransitionLength> bytes,
  bool explicit_start
) noexcept {
  const auto easing{static_cast<animation::Easing>(bytes[8])};
  if (!animation::IsValidEasing(easing)) {
    return std::nullopt;
  }

  return light::Transition{
    .duration = ReadUint32LE(bytes, 4),
    .from = explicit_start ? std::optional{ReadUint16LE(bytes, 0)}
                           : std::nullopt,
    .to = ReadUint16LE(bytes, 2),
    .easing = easing,
  };
}

}  // namespace detail

inline constexpr std::size_t kLightUpdateLength{
  2 + detail::kParameterOrder.size() * detail::kTransitionLength
};

constexpr void EncodeLightUpdate(
  std::span<std::uint8_t, kLightUpdateLength> bytes,
  const light::Update& update
) noexcept {
  assert(light::IsValidMask(update.mask()));
  bytes[0] = std::to_underlying(update.mask());
  bytes[1] = 0;

  auto data{bytes.subspan(2)};
  for (const auto parameter : detail::kParameterOrder) {
    const auto record{data.first<detail::kTransitionLength>()};
    data = data.subspan(detail::kTransitionLength);
    if (!light::Contains(update.mask(), parameter)) {
      std::ranges::fill(record, 0);
      continue;
    }

    const auto& value{update.transition(parameter)};
    if (value.from) {
      bytes[1] |= std::to_underlying(parameter);
    }
    detail::EncodeTransition(record, value);
  }
}

[[nodiscard]] constexpr std::optional<light::Update> DecodeLightUpdate(
  std::span<const std::uint8_t, kLightUpdateLength> bytes
) noexcept {
  const auto mask{static_cast<light::Parameter>(bytes[0])};
  const auto from_mask{static_cast<light::Parameter>(bytes[1])};
  if (!light::IsValidMask(mask) || !light::Contains(mask, from_mask)) {
    return std::nullopt;
  }

  light::Update update{};
  auto data{bytes.subspan(2)};
  for (const auto parameter : detail::kParameterOrder) {
    const auto record{data.first<detail::kTransitionLength>()};
    data = data.subspan(detail::kTransitionLength);
    if (!light::Contains(mask, parameter)) {
      continue;
    }

    const auto value{
      detail::DecodeTransition(record, light::Contains(from_mask, parameter))
    };
    if (!value) {
      return std::nullopt;
    }
    update.Assign(parameter, *value);
  }
  return update;
}

}  // namespace protocol
