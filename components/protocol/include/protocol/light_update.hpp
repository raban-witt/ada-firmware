#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <variant>

#include "animation/easing.hpp"
#include "control/instruction.hpp"
#include "light/update.hpp"
#include "protocol/detail/parameter_order.hpp"
#include "protocol/header.hpp"
#include "protocol/serialization.hpp"

namespace protocol {
namespace detail {

enum class Operation : std::uint8_t {
  Unchanged = 0,
  Set = 1,
  FadeTo = 2,
  FadeFromTo = 3,
};

using Operations = std::uint16_t;
inline constexpr std::array<std::size_t, 4> kOperationLengths{0, 2, 7, 9};
static_assert(kParameterOrder.size() <= 8);

[[nodiscard]] constexpr Operation
GetOperation(Operations operations, std::size_t index) noexcept {
  return static_cast<Operation>((operations >> (2 * index)) & 3u);
}

[[nodiscard]] constexpr Operations EncodeOperations(
  const light::Update& update
) noexcept {
  Operations operations{};
  for (std::size_t i{}; i < kParameterOrder.size(); ++i) {
    const auto parameter{kParameterOrder[i]};
    if (!light::Contains(update.mask(), parameter)) {
      continue;
    }
    const auto* value{
      std::get_if<control::Transition>(&update.instruction(parameter))
    };

    // The current wire format only supports transitions.
    if (!value) {
      return 0;
    }

    auto operation{Operation::Set};

    if (value->duration != 0) {
      operation = value->from ? Operation::FadeFromTo : Operation::FadeTo;
    }
    operations |= std::to_underlying(operation) << (2 * i);
  }
  return operations;
}

[[nodiscard]] constexpr std::size_t UpdateLength(
  Operations operations
) noexcept {
  std::size_t length{sizeof(Operations)};
  for (std::size_t i{}; i < kParameterOrder.size(); ++i) {
    length +=
      kOperationLengths[std::to_underlying(GetOperation(operations, i))];
  }
  return length;
}

}  // namespace detail

inline constexpr std::size_t kMaxLightUpdateLength{
  sizeof(detail::Operations) +
  detail::kParameterOrder.size() * detail::kOperationLengths.back()
};

struct DecodedUpdate {
  light::Update update;
  std::size_t consumed;
};

// Return zero without writing if the update is empty or the buffer too small.
[[nodiscard]] constexpr std::size_t EncodeLightUpdate(
  std::span<std::uint8_t> bytes,
  const light::Update& update
) noexcept {
  using detail::Operation;
  const auto operations{detail::EncodeOperations(update)};
  if (operations == 0 || bytes.size() < detail::UpdateLength(operations)) {
    return 0;
  }

  WriteUint16LE(bytes, 0, operations);
  std::size_t offset{sizeof(operations)};
  for (std::size_t i{}; i < detail::kParameterOrder.size(); ++i) {
    const auto operation{detail::GetOperation(operations, i)};
    if (operation == Operation::Unchanged) {
      continue;
    }
    const auto& value{std::get<control::Transition>(
      update.instruction(detail::kParameterOrder[i])
    )};
    if (operation == Operation::FadeFromTo) {
      WriteUint16LE(bytes, offset, *value.from);
      offset += 2;
    }
    WriteUint16LE(bytes, offset, value.to);
    offset += 2;
    if (operation != Operation::Set) {
      WriteUint32LE(bytes, offset, value.duration);
      offset += 4;
      bytes[offset++] = std::to_underlying(value.easing);
    }
  }
  return offset;
}

// Decode one prefix. A standalone packet must also check consumed == size.
[[nodiscard]] constexpr std::optional<DecodedUpdate> DecodeLightUpdate(
  std::span<const std::uint8_t> bytes
) noexcept {
  using detail::Operation;
  if (bytes.size() < sizeof(detail::Operations)) {
    return std::nullopt;
  }
  const auto operations{ReadUint16LE(bytes, 0)};
  if (operations == 0 || (operations >> (2 * detail::kParameterOrder.size())) ||
      bytes.size() < detail::UpdateLength(operations)) {
    return std::nullopt;
  }

  light::Update update;
  std::size_t offset{sizeof(operations)};
  for (std::size_t i{}; i < detail::kParameterOrder.size(); ++i) {
    const auto operation{detail::GetOperation(operations, i)};
    if (operation == Operation::Unchanged) {
      continue;
    }
    control::Transition value{};
    if (operation == Operation::FadeFromTo) {
      value.from = ReadUint16LE(bytes, offset);
      offset += 2;
    }
    value.to = ReadUint16LE(bytes, offset);
    offset += 2;
    if (operation != Operation::Set) {
      value.duration = ReadUint32LE(bytes, offset);
      offset += 4;
      value.easing = static_cast<animation::Easing>(bytes[offset++]);
      if (value.duration == 0 || !animation::IsValidEasing(value.easing)) {
        return std::nullopt;
      }
    }
    if (!update.Assign(detail::kParameterOrder[i], value)) {
      return std::nullopt;
    }
  }
  return DecodedUpdate{update, offset};
}

// An ESP-NOW command must consume the entire payload.
struct LightUpdate {
  static constexpr auto kCommandId{CommandId::LightUpdate};
  static constexpr std::size_t kMaxPayloadLength{kMaxLightUpdateLength};

  light::Update update{};

  constexpr bool operator==(const LightUpdate&) const = default;

  [[nodiscard]] constexpr std::size_t Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    return EncodeLightUpdate(bytes, update);
  }

  [[nodiscard]] static constexpr std::optional<LightUpdate> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    const auto decoded{DecodeLightUpdate(bytes)};
    if (!decoded || decoded->consumed != bytes.size()) {
      return std::nullopt;
    }
    return LightUpdate{decoded->update};
  }
};

}  // namespace protocol
