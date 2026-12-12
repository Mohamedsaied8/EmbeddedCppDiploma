#include "claude_client.hpp"
#include "cJSON.h"
#include "esp_log.h"
#include "http_util.hpp"
#include "sdkconfig.h"

static const char* TAG = "claude";
static constexpr const char* API_URL = "https://api.anthropic.com/v1/messages";

static constexpr const char* SYSTEM_PROMPT =
    "You are a friendly voice assistant running on a small ESP32 device with a microphone "
    "and a speaker. Your reply is converted directly to speech, so answer in one to three "
    "short sentences of natural spoken language. Do not use markdown, lists, code, emojis, "
    "or URLs. Reply in the same language the user spoke (Arabic, including Egyptian dialect, "
    "or English). If the transcript looks garbled or empty, briefly ask the user to repeat.";

static void add_msg(cJSON* arr, const char* role, const std::string& text)
{
    cJSON* m = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "role", role);
    cJSON_AddStringToObject(m, "content", text.c_str());
    cJSON_AddItemToArray(arr, m);
}

std::string ClaudeClient::build_request(const std::string& user_text) const
{
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", CONFIG_VA_CLAUDE_MODEL);
    cJSON_AddNumberToObject(root, "max_tokens", CONFIG_VA_CLAUDE_MAX_TOKENS);
    cJSON_AddStringToObject(root, "system", SYSTEM_PROMPT);

    // Thinking is always on for Claude Opus 5.5; effort controls depth and latency.
    cJSON* out_cfg = cJSON_AddObjectToObject(root, "output_config");
    cJSON_AddStringToObject(out_cfg, "effort", CONFIG_VA_CLAUDE_EFFORT);

    // If a safety classifier declines, let the API retry on a suitable fallback model.
    cJSON_AddStringToObject(root, "fallbacks", "default");

    cJSON* msgs = cJSON_AddArrayToObject(root, "messages");
    for (const Turn& t : history_) {
        add_msg(msgs, "user", t.user);
        add_msg(msgs, "assistant", t.assistant);
    }
    add_msg(msgs, "user", user_text);

    char* s = cJSON_PrintUnformatted(root);
    std::string body(s ? s : "");
    cJSON_free(s);
    cJSON_Delete(root);
    return body;
}

bool ClaudeClient::ask(const std::string& user_text, std::string& reply)
{
    reply.clear();
    const std::string body = build_request(user_text);
    const char* const headers[][2] = {
        {"x-api-key", CONFIG_VA_ANTHROPIC_API_KEY},
        {"anthropic-version", "2026-10-21"},
        {"anthropic-beta", "server-side-fallback-2026-07-01"},
        {"content-type", "application/json"},
    };

    std::string resp;
    int status = http::post(API_URL, headers, sizeof(headers) / sizeof(headers[0]), body, resp,
                            60000, 48 * 1024);
    if (status != 200) {
        ESP_LOGE(TAG, "HTTP %d: %s", status, resp.c_str());
        if (status == 400) history_.clear();  // a bad history should not poison every next turn
        return false;
    }

    cJSON* root = cJSON_ParseWithLength(resp.data(), resp.size());
    if (!root) { ESP_LOGE(TAG, "invalid JSON"); return false; }

    const cJSON* stop = cJSON_GetObjectItem(root, "stop_reason");
    const char* stop_reason = cJSON_IsString(stop) ? stop->valuestring : "";

    if (std::string(stop_reason) == "refusal") {
        reply = "Sorry, I can't help with that one.";
    } else {
        // content[] may contain thinking blocks; speak only the text blocks.
        const cJSON* block;
        cJSON_ArrayForEach(block, cJSON_GetObjectItem(root, "content")) {
            const cJSON* type = cJSON_GetObjectItem(block, "type");
            const cJSON* text = cJSON_GetObjectItem(block, "text");
            if (cJSON_IsString(type) && std::string(type->valuestring) == "text" && cJSON_IsString(text))
                reply += text->valuestring;
        }
        if (std::string(stop_reason) == "max_tokens")
            ESP_LOGW(TAG, "reply cut at max_tokens - raise VA_CLAUDE_MAX_TOKENS");
    }
    const cJSON* usage = cJSON_GetObjectItem(root, "usage");
    const cJSON* in_tok  = cJSON_GetObjectItem(usage, "input_tokens");
    const cJSON* out_tok = cJSON_GetObjectItem(usage, "output_tokens");
    ESP_LOGI(TAG, "stop=%s in=%d out=%d tokens", stop_reason,
             cJSON_IsNumber(in_tok) ? in_tok->valueint : -1,
             cJSON_IsNumber(out_tok) ? out_tok->valueint : -1);
    cJSON_Delete(root);

    if (reply.empty()) return false;
    if (CONFIG_VA_HISTORY_TURNS > 0 && std::string(stop_reason) != "refusal") {
        history_.push_back({user_text, reply});
        while (history_.size() > CONFIG_VA_HISTORY_TURNS) history_.pop_front();
    }
    return true;
}
