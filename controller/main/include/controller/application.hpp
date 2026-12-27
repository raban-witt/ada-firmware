#pragma once

#include <string_view>

#include "controller/cue.hpp"
#include "controller/serial.hpp"
#include "timing/time.hpp"

namespace controller {

class Radio;

class Application {
 public:
  Application(Radio& radio, protocol::SessionId session_id) noexcept
    : radio_{radio}, cue_{session_id} {}

  void Run();

 private:
  void PollCue();
  void Handle(serial::Request request);
  [[nodiscard]] const char* Status() const;
  [[nodiscard]] const char* PrepareFade();
  [[nodiscard]] const char* Go(std::string_view input);
  [[nodiscard]] const char* ExecuteManual(std::string_view input);

  Radio& radio_;
  Cue cue_;
  timing::LocalTime next_command_at_{};
};

}  // namespace controller
