#pragma once

#include <esp_err.h>

namespace application {

[[nodiscard]] esp_err_t InitPwm();

void Start();

}  // namespace application
