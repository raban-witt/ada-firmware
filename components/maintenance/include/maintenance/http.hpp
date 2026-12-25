#pragma once

#include <string_view>

#include <esp_err.h>
#include <esp_http_server.h>

namespace maintenance {

[[nodiscard]] esp_err_t StartAccessPoint(std::string_view password);
[[nodiscard]] esp_err_t HandleUpdate(httpd_req_t* request);

}  // namespace maintenance
