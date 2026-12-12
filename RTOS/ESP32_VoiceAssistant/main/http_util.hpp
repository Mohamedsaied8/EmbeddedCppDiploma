#pragma once
#include <string>
#include "esp_http_client.h"

namespace http {

/** HTTPS client using the ESP-IDF CA bundle. Caller must esp_http_client_cleanup(). */
esp_http_client_handle_t make_post(const char* url, int timeout_ms);

/** Write the whole buffer (esp_http_client_write may write partially). */
bool write_all(esp_http_client_handle_t c, const void* data, size_t len);

/** Read the full response body (up to max_len bytes) into out. */
bool read_body(esp_http_client_handle_t c, std::string& out, size_t max_len);

/** POST a complete body and read the response. Returns HTTP status or -1. */
int post(const char* url, const char* const headers[][2], size_t n_headers,
         const std::string& body, std::string& response, int timeout_ms, size_t max_resp);

}  // namespace http
