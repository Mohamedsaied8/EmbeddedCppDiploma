#include "stt_client.hpp"
#include <cstring>
#include "esp_log.h"
#include "http_util.hpp"
#include "sdkconfig.h"

static const char* TAG = "stt";
static constexpr const char* BOUNDARY = "----esp32va7MA4YWxkTrZu0gW";

static void add_field(std::string& s, const char* name, const char* value)
{
    s += "--"; s += BOUNDARY; s += "\r\n";
    s += "Content-Disposition: form-data; name=\""; s += name; s += "\"\r\n\r\n";
    s += value; s += "\r\n";
}

bool stt::transcribe(const AudioRecording& rec, std::string& text)
{
    // ---- multipart body = preamble | WAV header | PCM chunks | epilogue ----
    std::string pre;
    add_field(pre, "model", CONFIG_VA_STT_MODEL);
    add_field(pre, "response_format", "text");  // plain-text reply: no JSON parsing needed
    if (std::strlen(CONFIG_VA_STT_LANGUAGE)) add_field(pre, "language", CONFIG_VA_STT_LANGUAGE);
    pre += "--"; pre += BOUNDARY; pre += "\r\n";
    pre += "Content-Disposition: form-data; name=\"file\"; filename=\"speech.wav\"\r\n";
    pre += "Content-Type: audio/wav\r\n\r\n";
    std::string epi = std::string("\r\n--") + BOUNDARY + "--\r\n";

    uint8_t wav[44];
    rec.wav_header(wav);
    const size_t total = pre.size() + sizeof(wav) + rec.bytes() + epi.size();

    esp_http_client_handle_t c = http::make_post(CONFIG_VA_STT_URL, 30000);
    if (!c) return false;
    std::string auth = std::string("Bearer ") + CONFIG_VA_OPENAI_API_KEY;
    std::string ctype = std::string("multipart/form-data; boundary=") + BOUNDARY;
    esp_http_client_set_header(c, "Authorization", auth.c_str());
    esp_http_client_set_header(c, "Content-Type", ctype.c_str());

    bool ok = false;
    if (esp_http_client_open(c, total) == ESP_OK &&
        http::write_all(c, pre.data(), pre.size()) &&
        http::write_all(c, wav, sizeof(wav)) &&
        rec.for_each_chunk([&](const uint8_t* d, size_t n) { return http::write_all(c, d, n); }) &&
        http::write_all(c, epi.data(), epi.size()) &&
        esp_http_client_fetch_headers(c) >= 0) {
        int status = esp_http_client_get_status_code(c);
        if (http::read_body(c, text, 8 * 1024)) {
            if (status == 200) {
                while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
                ok = true;
            } else {
                ESP_LOGE(TAG, "HTTP %d: %s", status, text.c_str());
            }
        }
    } else {
        ESP_LOGE(TAG, "upload failed");
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return ok;
}
