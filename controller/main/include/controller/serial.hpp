#pragma once

#include <array>
#include <charconv>
#include <optional>
#include <string_view>

#include "protocol/cue_key.hpp"

namespace controller::serial {

// Fixed-width hex keeps even a tagged GO inside the existing 32-byte line.
[[nodiscard]] inline std::optional<protocol::CueKey>
ParseGo(std::string_view command) noexcept {
  if (command.size() != 20 || !command.starts_with("go ") || command[11] != ' ') {
    return {};
  }
  protocol::CueKey key{};
  const auto* start{command.data() + 3};
  const auto session{std::from_chars(start, start + 8, key.session_id, 16)};
  const auto cue{std::from_chars(start + 9, start + 17, key.cue_id, 16)};
  if (session.ec != std::errc{} || session.ptr != start + 8 ||
      cue.ec != std::errc{} || cue.ptr != start + 17 || !protocol::IsValid(key)) {
    return {};
  }
  return key;
}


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
