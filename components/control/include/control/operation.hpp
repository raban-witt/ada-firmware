#pragma once

#include <cstdint>

#include "control/bitmask.hpp"  // IWYU pragma: export

namespace control {

// Local capabilities, independent of wire operation codes.
enum class Operation : std::uint8_t {
  None = 0,
  Set = 1u << 0,
  Fade = 1u << 1,
  Hold = 1u << 2,
  Live = 1u << 3,
  All = Set | Fade | Hold | Live,
};

}  // namespace control
