#pragma once

#include <chrono>
#include <expected>

namespace receiver {

enum class ReplyError { Peer, Send, Delivery, Timeout };
using ReplyResult = std::expected<void, ReplyError>;

// ApplicationTask is the only sender. The callback has no packet ID.
class ReplySender {
 public:
  static constexpr auto kSendTimeout{std::chrono::milliseconds{1000}};

  template <typename Submit, typename Wait>
  [[nodiscard]] ReplyResult Send(Submit submit, Wait wait) noexcept {
    if (pending_) {
      // Discard the old completion, regardless of its delivery status.
      const auto previous{wait(std::chrono::milliseconds::zero())};
      if (previous == std::unexpected{ReplyError::Timeout}) {
        return std::unexpected{ReplyError::Send};
      }
      pending_ = false;
    }

    if (const auto result{submit()}; !result) {
      return result;
    }
    const auto result{wait(kSendTimeout)};
    pending_ = result == std::unexpected{ReplyError::Timeout};
    return result;
  }

 private:
  bool pending_{};
};

}  // namespace receiver
