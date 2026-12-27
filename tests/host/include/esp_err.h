#pragma once

// Minimal ESP-IDF error types for the hardware-independent host tests.
using esp_err_t = int;
inline constexpr esp_err_t ESP_OK{0};
inline constexpr esp_err_t ESP_ERR_NO_MEM{0x101};
inline constexpr esp_err_t ESP_ERR_INVALID_STATE{0x103};
