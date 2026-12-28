#pragma once

#include <cstdint>
#include <string_view>

#include <esp_err.h>
#include <esp_http_server.h>

namespace maintenance {

// Standalone maintenance and migration keep their original channel.
[[nodiscard]] esp_err_t StartAccessPoint(
  std::string_view password, std::uint8_t channel = 1
);
[[nodiscard]] esp_err_t HandleUpdate(httpd_req_t* request);

}  // namespace maintenance
