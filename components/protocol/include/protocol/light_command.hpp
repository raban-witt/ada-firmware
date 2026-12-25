#pragma once

#include <variant>

#include "protocol/fade.hpp"
#include "protocol/set.hpp"

namespace protocol {

using LightCommand = std::variant<LightSet, LightFadeTo, LightFadeFromTo>;

}  // namespace protocol
