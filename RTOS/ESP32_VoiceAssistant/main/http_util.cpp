#include "http_util.hpp"
#include "esp_crt_bundle.h"
#include "esp_log.h"

static const char* TAG = "http";

esp_http_client_handle_t http::make_post(const char* url, int timeout_ms)
{
    esp_http_client_config_t cfg = {};
    cfg.url               = url;
    cfg.method            = HTTP_METHOD_POST;
    cfg.timeout_ms        = timeout_ms;
    cfg.buffer_size       = 2048;
    cfg.buffer_size_tx    = 2048;   // room for the API-key headers
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    return esp_http_client_init(&cfg);
}

bool http::write_all(esp_http_client_handle_t c, const void* data, size_t len)
{
    auto* p = static_cast<const char*>(data);
    while (len > 0) {
        int n = esp_http_client_write(c, p, len);
        if (n <= 0) { ESP_LOGE(TAG, "write failed (%d)", n); return false; }
        p += n; len -= n;
    }
    return true;
}

bool http::read_body(esp_http_client_handle_t c, std::string& out, size_t max_len)
{
    out.clear();
    char buf[512];
    for (;;) {
        int n = esp_http_client_read(c, buf, sizeof(buf));
        if (n < 0) { ESP_LOGE(TAG, "read failed (%d)", n); return false; }
        if (n == 0) break;
        if (out.size() + n > max_len) { ESP_LOGE(TAG, "response larger than %u bytes", unsigned(max_len)); return false; }
        out.append(buf, n);
    }
    return true;
}

int http::post(const char* url, const char* const headers[][2], size_t n_headers,
               const std::string& body, std::string& response, int timeout_ms, size_t max_resp)
{
    esp_http_client_handle_t c = make_post(url, timeout_ms);
    if (!c) return -1;
    for (size_t i = 0; i < n_headers; ++i) esp_http_client_set_header(c, headers[i][0], headers[i][1]);

    int status = -1;
    if (esp_http_client_open(c, body.size()) == ESP_OK && write_all(c, body.data(), body.size()) &&
        esp_http_client_fetch_headers(c) >= 0) {
        status = esp_http_client_get_status_code(c);
        if (!read_body(c, response, max_resp)) status = -1;
    } else {
        ESP_LOGE(TAG, "request to %s failed", url);
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return status;
}
