#pragma once
/**
 * Shared RTOS objects and the global assistant state.
 *
 *   button_task ──PTT bit──▶ mic_task ──task notify──▶ assistant_task ──stream buffer──▶ speaker_task
 *                                                                    (STT → Claude → TTS)
 *   led_task reads the state and blinks accordingly.
 */
#include <atomic>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

enum class AssistantState : uint8_t {
    Connecting,  // waiting for Wi-Fi
    Idle,        // ready - hold the button to talk
    Listening,   // recording from the microphone
    Thinking,    // STT + LLM requests in flight
    Speaking,    // TTS audio is playing
    Error,       // last request failed (shown briefly, then Idle)
};

namespace app {

// Event-group bits
constexpr EventBits_t WIFI_CONNECTED_BIT = BIT0;
constexpr EventBits_t PTT_PRESSED_BIT    = BIT1;  // level: set while button is held

extern EventGroupHandle_t events;
extern TaskHandle_t       assistant_task_handle;  // notified by mic_task when a recording is ready

void init();
void set_state(AssistantState s);
AssistantState state();
const char* state_name(AssistantState s);

}  // namespace app
