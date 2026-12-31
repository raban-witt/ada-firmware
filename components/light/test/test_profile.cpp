#include "light/profile.hpp"

#include <concepts>
#include <cstddef>

#include "control/operation.hpp"
#include "control/profile.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"

namespace tests {
namespace {

static_assert(std::same_as<light::Profile::Parameter, light::Parameter>);
static_assert(std::same_as<light::Profile::State, light::State>);
static_assert(control::Profile<light::Profile>);

// A swap of two valid field pointers still passes generic validation.
using light::Parameter;
using light::State;
constexpr auto& kTable = light::Profile::kParameters;

static_assert(kTable.size() == 6);

constexpr bool Maps(std::size_t index, Parameter parameter, auto member) {
  return kTable[index].parameter == parameter &&
         kTable[index].member == member &&
         kTable[index].operations == control::Operation::All;
}

static_assert(Maps(0, Parameter::Red, &State::red));
static_assert(Maps(1, Parameter::Green, &State::green));
static_assert(Maps(2, Parameter::Blue, &State::blue));
static_assert(Maps(3, Parameter::White, &State::white));
static_assert(Maps(4, Parameter::Temperature, &State::temperature));
static_assert(Maps(5, Parameter::Brightness, &State::brightness));

}  // namespace
}  // namespace tests
