#include "app_state.hpp"
#include "esp_log.h"

namespace app {

EventGroupHandle_t events = nullptr;
TaskHandle_t assistant_task_handle = nullptr;

static std::atomic<AssistantState> s_state{AssistantState::Connecting};
static const char* TAG = "state";

void init() { events = xEventGroupCreate(); configASSERT(events); }

void set_state(AssistantState s)
{
    AssistantState old = s_state.exchange(s);
    if (old != s) ESP_LOGI(TAG, "%s -> %s", state_name(old), state_name(s));
}

AssistantState state() { return s_state.load(); }

const char* state_name(AssistantState s)
{
    switch (s) {
        case AssistantState::Connecting: return "CONNECTING";
        case AssistantState::Idle:       return "IDLE";
        case AssistantState::Listening:  return "LISTENING";
        case AssistantState::Thinking:   return "THINKING";
        case AssistantState::Speaking:   return "SPEAKING";
        case AssistantState::Error:      return "ERROR";
    }
    return "?";
}

}  // namespace app
