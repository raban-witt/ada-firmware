#pragma once

#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <variant>

#include "animation/easing.hpp"
#include "control/bitmask.hpp"
#include "control/instruction.hpp"
#include "control/timeline.hpp"
#include "light/parameter.hpp"
#include "light/update.hpp"
#include "protocol/detail/parameter_order.hpp"
#include "protocol/serialization.hpp"

namespace protocol {

class UpdateCodec {
  static constexpr void
  VisitInstructions(const light::Update& update, const auto& visit) noexcept {
    const auto mask{update.mask()};

    for (std::size_t i{}; i < detail::kParameterOrder.size(); ++i) {
      const auto parameter{detail::kParameterOrder[i]};

      if (!control::Contains(mask, parameter)) {
        continue;
      }

      std::visit(
        [&](const auto& value) { visit(i, value); },
        update.instruction(parameter)
      );
    }
  }

 public:
  [[nodiscard]] static constexpr std::size_t EncodedLength(
    const light::Update& update
  ) noexcept {
    if (update.mask() == light::Parameter::None) {
      return 0;
    }

    std::size_t length{1};  // Instruction count.

    VisitInstructions(update, [&](auto, const auto& value) {
      length += InstructionLength(value);
    });

    return length;
  }

  // Return nullopt without writing if the update is empty or the buffer too
  // small.
  [[nodiscard]] static constexpr std::optional<std::size_t>
  Encode(std::span<std::uint8_t> bytes, const light::Update& update) noexcept {
    const auto length{EncodedLength(update)};

    if (length == 0 || bytes.size() < length) {
      return std::nullopt;
    }

    std::size_t offset{};

    bytes[offset++] = static_cast<std::uint8_t>(
      std::popcount(std::to_underlying(update.mask()))
    );

    VisitInstructions(update, [&](auto index, const auto& value) {
      offset += EncodeInstruction(bytes.subspan(offset), index, value);
    });

    assert(offset == length);
    return offset;
  }

  [[nodiscard]] static constexpr bool DecodeInto(
    std::span<const std::uint8_t> bytes,
    light::Update& update
  ) noexcept {
    return DecodePrefixInto(bytes, update) == bytes.size();
  }

  // Decode one prefix. The caller decides whether trailing bytes are valid.
  // On failure, discard the partially decoded result.
  [[nodiscard]] static constexpr std::optional<std::size_t> DecodePrefixInto(
    std::span<const std::uint8_t> bytes,
    light::Update& update
  ) noexcept {
    if (bytes.empty()) {
      return std::nullopt;
    }

    const auto count{bytes.front()};

    if (count == 0 || count > detail::kParameterOrder.size()) {
      return std::nullopt;
    }

    update.Reset();

    auto remaining{bytes.subspan(1)};

    for (std::size_t i{}; i < count; ++i) {
      if (!DecodeInstruction(remaining, update)) {
        return std::nullopt;
      }
    }

    return bytes.size() - remaining.size();
  }

 private:
  using Input = std::span<const std::uint8_t>;

  enum class Operation : std::uint8_t {
    Timeline = 0x01,
    Hold = 0x02,
    Live = 0x03,
  };

  enum class ActionFlags : std::uint8_t {
    None = 0,
    HasStart = 1u << 0,
    HasDuration = 1u << 1,
    HasFrom = 1u << 2,
    All = HasStart | HasDuration | HasFrom,
  };

  static constexpr std::uint8_t kParameterShift{4};
  static constexpr std::uint8_t kOperationMask{0x0F};

  // Byte offsets from the start of the instruction, including the descriptor.
  struct LiveLayout {
    static constexpr std::size_t kDescriptor{0};
    static constexpr std::size_t kSignalId{1};
    static constexpr std::size_t kInputMin{2};
    static constexpr std::size_t kInputMax{4};
    static constexpr std::size_t kFrom{6};
    static constexpr std::size_t kTo{8};
    static constexpr std::size_t kMappingEasing{10};
    static constexpr std::size_t kDuration{11};
    static constexpr std::size_t kEasing{15};
    static constexpr std::size_t kLength{16};
  };

  static_assert(detail::kParameterOrder.size() <= 16);

  [[nodiscard]] static constexpr ActionFlags Flags(
    const control::Action& action
  ) noexcept {
    ActionFlags flags{ActionFlags::None};

    if (action.start != 0) {
      flags = flags | ActionFlags::HasStart;
    }

    if (action.duration != 0) {
      flags = flags | ActionFlags::HasDuration;
    }

    if (action.from) {
      flags = flags | ActionFlags::HasFrom;
    }

    return flags;
  }

  [[nodiscard]] static constexpr std::uint8_t
  Descriptor(std::size_t index, Operation operation) noexcept {
    assert(index < detail::kParameterOrder.size());

    return static_cast<std::uint8_t>(
      (index << kParameterShift) | std::to_underlying(operation)
    );
  }

  [[nodiscard]] static constexpr std::size_t ActionLength(
    ActionFlags flags
  ) noexcept {
    std::size_t length{3};  // Flags and target value.

    if (control::Contains(flags, ActionFlags::HasStart)) {
      length += 4;
    }

    if (control::Contains(flags, ActionFlags::HasDuration)) {
      length += 5;  // Duration and easing.
    }

    if (control::Contains(flags, ActionFlags::HasFrom)) {
      length += 2;
    }

    return length;
  }

  [[nodiscard]] static constexpr std::size_t InstructionLength(
    const control::Timeline& timeline
  ) noexcept {
    std::size_t length{2};  // Descriptor and action count.

    for (std::size_t i{}; i < timeline.count; ++i) {
      length += ActionLength(Flags(timeline.actions[i]));
    }

    return length;
  }

  [[nodiscard]] static constexpr std::size_t InstructionLength(
    const control::Hold&
  ) noexcept {
    return 1;  // Descriptor only.
  }

  [[nodiscard]] static constexpr std::size_t InstructionLength(
    const control::LiveTransition&
  ) noexcept {
    return LiveLayout::kLength;
  }

  [[nodiscard]] static constexpr std::size_t EncodeAction(
    std::span<std::uint8_t> bytes,
    const control::Action& action
  ) noexcept {
    const auto flags{Flags(action)};
    assert(bytes.size() >= ActionLength(flags));

    std::size_t offset{};
    bytes[offset++] = std::to_underlying(flags);

    if (control::Contains(flags, ActionFlags::HasStart)) {
      WriteUint32LE(bytes, offset, action.start);
      offset += 4;
    }

    if (control::Contains(flags, ActionFlags::HasDuration)) {
      WriteUint32LE(bytes, offset, action.duration);
      offset += 4;
      bytes[offset++] = std::to_underlying(action.easing);
    }

    if (control::Contains(flags, ActionFlags::HasFrom)) {
      WriteUint16LE(bytes, offset, *action.from);
      offset += 2;
    }

    WriteUint16LE(bytes, offset, action.to);
    offset += 2;

    assert(offset == ActionLength(flags));
    return offset;
  }

  [[nodiscard]] static constexpr std::size_t EncodeInstruction(
    std::span<std::uint8_t> bytes,
    std::size_t index,
    const control::Timeline& timeline
  ) noexcept {
    assert(bytes.size() >= InstructionLength(timeline));

    std::size_t offset{};
    bytes[offset++] = Descriptor(index, Operation::Timeline);
    bytes[offset++] = timeline.count;

    for (std::size_t i{}; i < timeline.count; ++i) {
      offset += EncodeAction(bytes.subspan(offset), timeline.actions[i]);
    }

    assert(offset == InstructionLength(timeline));
    return offset;
  }

  [[nodiscard]] static constexpr std::size_t EncodeInstruction(
    std::span<std::uint8_t> bytes,
    std::size_t index,
    const control::Hold&
  ) noexcept {
    assert(!bytes.empty());

    bytes[0] = Descriptor(index, Operation::Hold);
    return 1;
  }

  [[nodiscard]] static constexpr std::size_t EncodeInstruction(
    std::span<std::uint8_t> bytes,
    std::size_t index,
    const control::LiveTransition& live
  ) noexcept {
    assert(bytes.size() >= LiveLayout::kLength);

    const auto& mapping{live.mapping};

    bytes[LiveLayout::kDescriptor] = Descriptor(index, Operation::Live);
    bytes[LiveLayout::kSignalId] = mapping.signal_id;
    WriteUint16LE(bytes, LiveLayout::kInputMin, mapping.input_min);
    WriteUint16LE(bytes, LiveLayout::kInputMax, mapping.input_max);
    WriteUint16LE(bytes, LiveLayout::kFrom, mapping.from);
    WriteUint16LE(bytes, LiveLayout::kTo, mapping.to);
    bytes[LiveLayout::kMappingEasing] = std::to_underlying(mapping.easing);
    WriteUint32LE(bytes, LiveLayout::kDuration, live.duration);
    bytes[LiveLayout::kEasing] = std::to_underlying(live.easing);

    return LiveLayout::kLength;
  }

  [[nodiscard]] static constexpr bool IsValidFlags(ActionFlags flags) noexcept {
    if (!control::Contains(ActionFlags::All, flags)) {
      return false;
    }

    if (control::Contains(flags, ActionFlags::HasFrom) &&
        !control::Contains(flags, ActionFlags::HasDuration)) {
      return false;
    }

    return true;
  }

  [[nodiscard]] static constexpr bool
  DecodeAction(Input& bytes, control::Action& action) noexcept {
    if (bytes.empty()) {
      return false;
    }

    const auto flags{static_cast<ActionFlags>(bytes.front())};

    if (!IsValidFlags(flags)) {
      return false;
    }

    const auto length{ActionLength(flags)};

    if (bytes.size() < length) {
      return false;
    }

    control::Action decoded{};
    std::size_t offset{1};  // Flags.

    if (control::Contains(flags, ActionFlags::HasStart)) {
      decoded.start = ReadUint32LE(bytes, offset);
      offset += 4;
    }

    if (control::Contains(flags, ActionFlags::HasDuration)) {
      decoded.duration = ReadUint32LE(bytes, offset);
      offset += 4;
      decoded.easing = static_cast<animation::Easing>(bytes[offset++]);
    }

    if (control::Contains(flags, ActionFlags::HasFrom)) {
      decoded.from = ReadUint16LE(bytes, offset);
      offset += 2;
    }

    decoded.to = ReadUint16LE(bytes, offset);
    offset += 2;

    assert(offset == length);

    // Reject non-canonical representations.
    if (Flags(decoded) != flags) {
      return false;
    }

    action = decoded;
    bytes = bytes.subspan(offset);

    return true;
  }

  [[nodiscard]] static constexpr bool
  DecodeTimeline(Input& bytes, control::Timeline& timeline) noexcept {
    if (bytes.size() < 2) {
      return false;
    }

    const auto count{bytes[1]};

    if (count == 0 || count > control::kMaxActions) {
      return false;
    }

    control::Timeline decoded{.count = count};
    auto remaining{bytes.subspan(2)};

    for (std::size_t i{}; i < count; ++i) {
      if (!DecodeAction(remaining, decoded.actions[i])) {
        return false;
      }
    }

    timeline = decoded;
    bytes = remaining;

    return true;
  }

  [[nodiscard]] static constexpr bool
  DecodeLive(Input& bytes, control::LiveTransition& live) noexcept {
    if (bytes.size() < LiveLayout::kLength) {
      return false;
    }

    const control::LiveTransition decoded{
      .mapping =
        {
          .signal_id = bytes[LiveLayout::kSignalId],
          .input_min = ReadUint16LE(bytes, LiveLayout::kInputMin),
          .input_max = ReadUint16LE(bytes, LiveLayout::kInputMax),
          .from = ReadUint16LE(bytes, LiveLayout::kFrom),
          .to = ReadUint16LE(bytes, LiveLayout::kTo),
          .easing =
            static_cast<animation::Easing>(bytes[LiveLayout::kMappingEasing]),
        },
      .duration = ReadUint32LE(bytes, LiveLayout::kDuration),
      .easing = static_cast<animation::Easing>(bytes[LiveLayout::kEasing]),
    };

    // Reject non-canonical representations.
    if (decoded.duration == 0 && decoded.easing != animation::Easing::Linear) {
      return false;
    }

    live = decoded;
    bytes = bytes.subspan(LiveLayout::kLength);

    return true;
  }

  [[nodiscard]] static constexpr bool
  DecodeInstruction(Input& bytes, light::Update& update) noexcept {
    if (bytes.empty()) {
      return false;
    }

    const auto descriptor{bytes.front()};

    const auto index{static_cast<std::size_t>(descriptor >> kParameterShift)};

    const auto operation{static_cast<Operation>(descriptor & kOperationMask)};

    if (index >= detail::kParameterOrder.size()) {
      return false;
    }

    const auto parameter{detail::kParameterOrder[index]};

    // Each parameter may occur only once per update.
    if (control::Contains(update.mask(), parameter)) {
      return false;
    }

    auto remaining{bytes};

    switch (operation) {
      case Operation::Timeline: {
        control::Timeline timeline{};

        if (!DecodeTimeline(remaining, timeline) ||
            !update.Assign(parameter, timeline)) {
          return false;
        }
        break;
      }

      case Operation::Hold: {
        if (!update.Assign(parameter, control::Hold{})) {
          return false;
        }

        remaining = remaining.subspan(1);
        break;
      }

      case Operation::Live: {
        control::LiveTransition live{};

        if (!DecodeLive(remaining, live) || !update.Assign(parameter, live)) {
          return false;
        }
        break;
      }

      default:
        return false;
    }

    bytes = remaining;
    return true;
  }
};

}  // namespace protocol
