/**
 * ESP32 Voice Assistant - FreeRTOS on ESP-IDF
 *
 * Hold the button and speak; release it to send.
 * Pipeline: INMP441 mic -> speech-to-text -> Claude -> text-to-speech -> MAX98357A speaker.
 *
 * Tasks (priority, core):
 *   button_task    (5, any)  debounces the push-to-talk button, drives PTT_PRESSED_BIT
 *   mic_task       (6, 1)    records while PTT_PRESSED_BIT is set, then notifies assistant_task
 *   assistant_task (4, 0)    STT -> Claude -> TTS (network work, big stack for TLS)
 *   speaker_task   (6, 1)    drains the PCM stream buffer into I2S
 *   led_task       (1, any)  shows the current state
 */
#include <string>
#include "app_state.hpp"
#include "audio_recording.hpp"
#include "claude_client.hpp"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "microphone.hpp"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "speaker.hpp"
#include "stt_client.hpp"
#include "tts_client.hpp"
#include "wifi.hpp"

static const char* TAG = "main";

static Microphone      s_mic;
static Speaker         s_speaker;
static ClaudeClient    s_claude;
static AudioRecording* s_recording = nullptr;

static constexpr float MIN_RECORD_SECONDS = 0.4f;  // ignore accidental taps

// ---------------------------------------------------------------- button_task
static void button_task(void*)
{
    const auto pin = static_cast<gpio_num_t>(CONFIG_VA_BUTTON_GPIO);
    gpio_config_t io = {};
    io.pin_bit_mask = 1ULL << pin;
    io.mode         = GPIO_MODE_INPUT;
    io.pull_up_en   = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&io));

    bool pressed = false;
    int  stable  = 0;
    for (;;) {
        bool level_pressed = gpio_get_level(pin) == 0;  // active low
        stable = (level_pressed != pressed) ? stable + 1 : 0;
        if (stable >= 3) {                              // 30 ms debounce
            pressed = level_pressed;
            stable  = 0;
            if (pressed && app::state() == AssistantState::Idle) {
                xEventGroupSetBits(app::events, app::PTT_PRESSED_BIT);
            } else if (!pressed) {
                xEventGroupClearBits(app::events, app::PTT_PRESSED_BIT);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// ------------------------------------------------------------------- mic_task
static void mic_task(void*)
{
    static int16_t pcm[256];
    for (;;) {
        // Wait (without clearing) until the button is held.
        xEventGroupWaitBits(app::events, app::PTT_PRESSED_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

        app::set_state(AssistantState::Listening);
        s_recording->clear();
        s_mic.start();
        while (xEventGroupGetBits(app::events) & app::PTT_PRESSED_BIT) {
            size_t n = s_mic.read(pcm, 256, 100);
            if (n && !s_recording->append(pcm, n)) {
                ESP_LOGW(TAG, "max recording length reached");
                break;
            }
        }
        s_mic.stop();
        // If we stopped because the buffer filled, wait for release so we don't re-trigger.
        while (xEventGroupGetBits(app::events) & app::PTT_PRESSED_BIT) vTaskDelay(pdMS_TO_TICKS(20));

        ESP_LOGI(TAG, "recorded %.2f s", s_recording->seconds());
        if (s_recording->seconds() < MIN_RECORD_SECONDS) {
            app::set_state(AssistantState::Idle);
            continue;
        }
        // Hand the recording to assistant_task and wait until it is done with it.
        app::set_state(AssistantState::Thinking);
        xTaskNotifyGive(app::assistant_task_handle);
        while (app::state() != AssistantState::Idle) vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// ------------------------------------------------------------- assistant_task
static void fail(const char* what)
{
    ESP_LOGE(TAG, "%s failed", what);
    app::set_state(AssistantState::Error);
    vTaskDelay(pdMS_TO_TICKS(1500));
    app::set_state(AssistantState::Idle);
}

static void assistant_task(void*)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int64_t t0 = esp_timer_get_time();

        std::string question;
        if (!stt::transcribe(*s_recording, question)) { fail("speech-to-text"); continue; }
        ESP_LOGI(TAG, "You said: \"%s\"", question.c_str());
        if (question.empty()) { app::set_state(AssistantState::Idle); continue; }
        int64_t t1 = esp_timer_get_time();

        std::string answer;
        if (!s_claude.ask(question, answer)) { fail("Claude request"); continue; }
        ESP_LOGI(TAG, "Claude: \"%s\"", answer.c_str());
        int64_t t2 = esp_timer_get_time();

        app::set_state(AssistantState::Speaking);
        bool ok = tts::speak(answer, s_speaker);
        s_speaker.wait_until_drained();
        ESP_LOGI(TAG, "latency: STT %lld ms, LLM %lld ms, total %lld ms | free heap %u (min %u)",
                 (t1 - t0) / 1000, (t2 - t1) / 1000, (esp_timer_get_time() - t0) / 1000,
                 unsigned(esp_get_free_heap_size()), unsigned(esp_get_minimum_free_heap_size()));
        if (!ok) { fail("text-to-speech"); continue; }
        app::set_state(AssistantState::Idle);
    }
}

// --------------------------------------------------------------- speaker_task
static void speaker_task(void*) { s_speaker.run(); }

// ------------------------------------------------------------------- led_task
static void led_task(void*)
{
    const auto pin = static_cast<gpio_num_t>(CONFIG_VA_LED_GPIO);
    gpio_reset_pin(pin);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
    uint32_t tick = 0;
    for (;;) {
        bool on = false;
        switch (app::state()) {
            case AssistantState::Connecting: on = (tick % 10) < 1; break;  // short blip
            case AssistantState::Idle:       on = false;           break;
            case AssistantState::Listening:  on = true;            break;  // solid
            case AssistantState::Thinking:   on = (tick % 2);      break;  // fast blink
            case AssistantState::Speaking:   on = (tick % 6) < 3;  break;  // slow blink
            case AssistantState::Error:      on = (tick % 4) < 1;  break;
        }
        gpio_set_level(pin, on);
        ++tick;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// ------------------------------------------------------------------- app_main
extern "C" void app_main(void)
{
    esp_err_t err = nvs_flash_init();  // required by the Wi-Fi driver
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    if (!*CONFIG_VA_ANTHROPIC_API_KEY || !*CONFIG_VA_OPENAI_API_KEY)
        ESP_LOGW(TAG, "API keys are empty - set them with `idf.py menuconfig`");

    app::init();
    s_recording = new AudioRecording(CONFIG_VA_MIC_SAMPLE_RATE,
                                     size_t(CONFIG_VA_MAX_RECORD_SECONDS) * CONFIG_VA_MIC_SAMPLE_RATE * 2);
    s_mic.init();
    s_speaker.init();

    xTaskCreate(led_task, "led", 2048, nullptr, 1, nullptr);
    wifi::start();

    xTaskCreatePinnedToCore(speaker_task, "speaker", 4096, nullptr, 6, nullptr, 1);
    xTaskCreatePinnedToCore(assistant_task, "assistant", 12 * 1024, nullptr, 4, &app::assistant_task_handle, 0);
    xTaskCreatePinnedToCore(mic_task, "mic", 4096, nullptr, 6, nullptr, 1);

    ESP_LOGI(TAG, "waiting for Wi-Fi...");
    xEventGroupWaitBits(app::events, app::WIFI_CONNECTED_BIT, pdFALSE, pdTRUE, portMAX_DELAY);
    app::set_state(AssistantState::Idle);
    xTaskCreate(button_task, "button", 2048, nullptr, 5, nullptr);
    ESP_LOGI(TAG, "ready - hold the button (GPIO%d) and speak. Free heap: %u bytes",
             CONFIG_VA_BUTTON_GPIO, unsigned(esp_get_free_heap_size()));
}
