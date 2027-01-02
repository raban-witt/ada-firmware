#include "control/timeline.hpp"

#include <limits>

#include "animation/easing.hpp"
#include "animation/timing.hpp"
#include "control/operation.hpp"

namespace tests {
namespace {

using animation::Duration;
using animation::Easing;
using control::Action;
using control::MakeTimeline;
using control::Operation;
using control::Timeline;

constexpr Action kSet{.start = 100, .to = 42};
constexpr Action kTo{.start = 100, .duration = 200, .to = 500};
constexpr Action kFromTo{
  .start = 300, .duration = 100, .from = 0, .to = 42, .easing = Easing::CubicOut
};

static_assert(kSet.RequiredOperation() == Operation::Set);
static_assert(kTo.RequiredOperation() == Operation::Fade);
static_assert(kFromTo.RequiredOperation() == Operation::Fade);

// An explicit start value needs no separate Set permission.
constexpr auto kFades = MakeTimeline({kTo, kFromTo});
static_assert(kFades.count == 2);
static_assert(kFades.actions[0] == kTo);
static_assert(kFades.actions[1] == kFromTo);
static_assert([] {
  auto timeline = kFades;
  return timeline.Normalize() == Operation::Fade && timeline == kFades;
}());

constexpr auto kDelayedSet = MakeTimeline({kSet});
static_assert(Timeline{kDelayedSet}.Normalize() == Operation::Set);

// A zero-duration action may precede a fade at the same timestamp.
constexpr auto kMixed = MakeTimeline({kSet, kTo, kFromTo});
static_assert(
  Timeline{kMixed}.Normalize() == (Operation::Set | Operation::Fade)
);

// The last slot contributes to the mask, even after a gap.
constexpr auto kFull = MakeTimeline({
  {.duration = 1},
  {.start = 1, .duration = 1},
  {.start = 2, .duration = 1},
  {.start = 3, .duration = 1},
  {.start = 4, .duration = 1},
  {.start = 10, .to = 0},
});
static_assert(kFull.count == control::kMaxActions);
static_assert(
  Timeline{kFull}.Normalize() == (Operation::Set | Operation::Fade)
);

static_assert(Timeline{}.Normalize() == Operation::None);
static_assert(
  Timeline{.count = control::kMaxActions + 1}.Normalize() == Operation::None
);

// Only active slots participate in validation and permission checks.
constexpr auto kUnusedSlot = [] {
  auto timeline = kFades;
  timeline.actions[2] = Action{.easing = Easing::Count};
  return timeline;
}();
static_assert(Timeline{kUnusedSlot}.Normalize() == Operation::Fade);

// A zero-duration FromTo becomes a Set without changing its target.
constexpr auto kInstant = MakeTimeline({
  {.from = 10, .to = 20, .easing = Easing::QuadIn},
});
static_assert([] {
  auto timeline = kInstant;
  return timeline.Normalize() == Operation::Set &&
         timeline.actions[0] == Action{.to = 20};
}());

constexpr Action kInvalidFade{.duration = 1, .easing = Easing::Count};
static_assert(
  MakeTimeline({{.to = 1}, kInvalidFade}).Normalize() == Operation::None
);
static_assert(
  MakeTimeline({{.easing = Easing::Count}}).Normalize() == Operation::None
);
static_assert(
  MakeTimeline({kSet, {.start = 99}}).Normalize() == Operation::None
);
static_assert(
  MakeTimeline({kTo, {.start = 299}}).Normalize() == Operation::None
);

// An end time exactly at the limit is representable.
constexpr auto kMax = std::numeric_limits<Duration>::max();
static_assert(
  MakeTimeline({{.start = kMax - 1, .duration = 1}}).Normalize() ==
    Operation::Fade
);
static_assert(MakeTimeline({{.start = kMax}}).Normalize() == Operation::Set);
static_assert(
  MakeTimeline({{.start = kMax - 1, .duration = 2}}).Normalize() ==
    Operation::None
);

constexpr auto kScheduled = MakeTimeline({
  {.start = 10, .to = 1},
  {.start = 10, .duration = 20, .to = 2},
  {.start = 50, .to = 3},
});
static_assert(
  Timeline{kScheduled}.Normalize() == (Operation::Set | Operation::Fade)
);
static_assert(kScheduled.Duration() == 50);
static_assert(!kScheduled.ActionIndexAt(9));
static_assert(kScheduled.ActionIndexAt(10) == 1);
static_assert(kScheduled.ActionIndexAt(49) == 1);
static_assert(kScheduled.ActionIndexAt(50) == 2);
static_assert(kScheduled.ActionIndexAt(kMax) == 2);
static_assert(kScheduled.RequiresInitialValue());
static_assert(!kInstant.RequiresInitialValue());
static_assert(MakeTimeline({{.duration = 1}}).RequiresInitialValue());
static_assert(!MakeTimeline({{.duration = 1, .from = 0}}).RequiresInitialValue());
static_assert(MakeTimeline({kFromTo}).RequiresInitialValue());
static_assert(MakeTimeline({kFromTo}).Duration() == 400);

}  // namespace
}  // namespace tests
