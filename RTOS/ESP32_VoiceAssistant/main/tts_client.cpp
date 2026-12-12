#include "tts_client.hpp"
#include "cJSON.h"
#include "esp_log.h"
#include "http_util.hpp"
#include "sdkconfig.h"
#include "speaker.hpp"

static const char* TAG = "tts";
static constexpr size_t MAX_TTS_CHARS = 4000;  // API input limit is 4096

bool tts::speak(const std::string& text, Speaker& speaker)
{
    std::string input = text;
    if (input.size() > MAX_TTS_CHARS) {
        ESP_LOGW(TAG, "reply is %u chars, speaking the first %u", unsigned(input.size()), unsigned(MAX_TTS_CHARS));
        input.resize(MAX_TTS_CHARS);
    }

    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", CONFIG_VA_TTS_MODEL);
    cJSON_AddStringToObject(root, "voice", CONFIG_VA_TTS_VOICE);
    cJSON_AddStringToObject(root, "input", input.c_str());
    cJSON_AddStringToObject(root, "response_format", "pcm");  // raw 24 kHz, 16-bit, mono, LE
    char* s = cJSON_PrintUnformatted(root);
    std::string body(s ? s : "");
    cJSON_free(s);
    cJSON_Delete(root);

    esp_http_client_handle_t c = http::make_post(CONFIG_VA_TTS_URL, 30000);
    if (!c) return false;
    std::string auth = std::string("Bearer ") + CONFIG_VA_OPENAI_API_KEY;
    esp_http_client_set_header(c, "Authorization", auth.c_str());
    esp_http_client_set_header(c, "Content-Type", "application/json");

    bool ok = false;
    if (esp_http_client_open(c, body.size()) == ESP_OK && http::write_all(c, body.data(), body.size()) &&
        esp_http_client_fetch_headers(c) >= 0) {
        int status = esp_http_client_get_status_code(c);
        if (status != 200) {
            std::string err;
            http::read_body(c, err, 4096);
            ESP_LOGE(TAG, "HTTP %d: %s", status, err.c_str());
        } else {
            // Stream: play audio while the rest is still downloading.
            static uint8_t buf[2048];
            size_t total = 0;
            speaker.begin_stream();
            for (;;) {
                int n = esp_http_client_read(c, reinterpret_cast<char*>(buf), sizeof(buf));
                if (n < 0) { ESP_LOGE(TAG, "read error"); break; }
                if (n == 0) { ok = true; break; }
                speaker.play(buf, n);
                total += n;
            }
            ESP_LOGI(TAG, "streamed %u bytes (%.1f s)", unsigned(total),
                     total / (2.0f * CONFIG_VA_SPK_SAMPLE_RATE));
        }
    } else {
        ESP_LOGE(TAG, "request failed");
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return ok;
}
