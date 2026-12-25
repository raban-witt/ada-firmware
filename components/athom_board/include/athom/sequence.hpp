#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "athom/output.hpp"

namespace athom {

// One owner (the output task). The writer returns zero on success.
// Wait after every decrease, including a standalone blackout. A subsequent
// command can arrive before the next timer tick.
class Sequence {
 public:
  template <typename WriteFrame, typename Wait>
  [[nodiscard]] int
  Write(const Duties& next, WriteFrame write, Wait wait) noexcept {
    if (unknown_) {
      if (const auto error{Clear(write, wait)}; error != 0) {
        return error;
      }
    }

    auto reduced{previous_};
    for (std::size_t i{}; i < next.size(); ++i) {
      reduced[i] = std::min(previous_[i], next[i]);
    }

    if (reduced != previous_) {
      if (const auto error{write(reduced)}; error != 0) {
        Clear(write, wait);
        return error;
      }
      wait();
    }

    if (next != reduced) {
      if (const auto error{write(next)}; error != 0) {
        Clear(write, wait);
        return error;
      }
    }

    previous_ = next;
    return 0;
  }

 private:
  template <typename WriteFrame, typename Wait>
  int Clear(WriteFrame& write, Wait& wait) noexcept {
    const auto error{write(Duties{})};
    unknown_ = error != 0;
    if (!unknown_) {
      wait();
      previous_ = {};
    }
    return error;
  }

  Duties previous_{};
  bool unknown_{};
};

// Round up, then allow one extra microsecond for timer quantization.
inline constexpr std::uint32_t kSettleUs{
  (1'000'000u + PwmTimer::kFrequencyHz - 1u) / PwmTimer::kFrequencyHz + 1u
};

}  // namespace athom
