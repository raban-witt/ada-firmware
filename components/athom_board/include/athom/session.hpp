#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace athom {

struct Slot {
  std::uint32_t address;
  std::uint32_t size;

  constexpr bool operator==(const Slot&) const = default;
};

inline constexpr Slot kReceiverSlot{0x10000, 0x180000};
inline constexpr Slot kMigrationSlot{0x190000, 0x180000};

[[nodiscard]] constexpr bool ValidLayout(
  std::size_t count, Slot running, Slot other, std::string_view project
) noexcept {
  return count == 2 && running == kReceiverSlot && other == kMigrationSlot &&
         project == "ada_migration";
}

enum class Phase { Locked, Ready, Running, Failed };

[[nodiscard]] constexpr bool CanStart(
  Phase phase, bool return_selected, std::string_view action, std::size_t size
) noexcept {
  return phase == Phase::Ready && return_selected && size == 0 &&
         action == "start-receiver";
}

[[nodiscard]] constexpr bool
CanReturn(std::string_view action, std::size_t size) noexcept {
  return size == 0 && action == "return-to-migration";
}

}  // namespace athom
