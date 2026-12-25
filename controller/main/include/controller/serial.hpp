#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace controller::serial {

struct Request {
  std::string_view tag;
  std::string_view command;
};

// Views remain valid until the next character is pushed.
class Reader {
 public:
  [[nodiscard]] std::optional<Request> Push(char c) noexcept {
    if (c != '\r' && c != '\n') {
      if (size_ < line_.size()) {
        line_[size_++] = c;
      } else {
        overflow_ = true;
      }
      return {};
    }

    const std::string_view line{line_.data(), size_};
    size_ = 0;
    if (overflow_) {
      overflow_ = false;
      return {};
    }
    if (line.empty()) {
      return {};
    }
    if (!line.starts_with('@')) {
      return Request{{}, line};
    }
    if (line.size() < 11 || line[9] != ' ' ||
        line.substr(1, 8).find_first_not_of("0123456789abcdef") !=
          std::string_view::npos) {
      return {};
    }
    return Request{line.substr(0, 9), line.substr(10)};
  }

 private:
  std::array<char, 32> line_{};
  std::size_t size_{};
  bool overflow_{};
};

}  // namespace controller::serial
