/*
 * app_tasks.cpp
 *
 *  FreeRTOS tasks of the predictive-maintenance application.
 *  See app_tasks.h for the architecture diagram.
 */

#include "app_tasks.h"
#include "app_config.h"
#include "board.h"
#include "text.h"
#include "uart.h"
#include "vibration_model.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

namespace app {

using namespace config;

// ============================================================================
//  Messages
// ============================================================================
namespace {

enum class EventType : uint8_t {
    Vibration,          // one 1-second window: features + ML prediction
    VibrationError,     // MPU6050 stopped answering
    Climate,            // DHT11 reading
    ClimateError,
    Button
};

enum class ButtonId : uint8_t { Run, Ack, Mode };

struct MonitorEvent {
    EventType type;
    union {
        struct { ml::Features features; ml::Prediction prediction; } vib;
        struct { float tempC; float humidity; }                     climate;
        struct { ButtonId id; button::Event event; }                button;
    };
};

struct RawSample { int16_t xMg, yMg, zMg; };

// ============================================================================
//  Task configuration (stack in words)
// ============================================================================
struct TaskConfig {
    const char*  name;
    uint16_t     stackWords;
    UBaseType_t  priority;
};

constexpr TaskConfig kVibrationTask {"Vibration", 256U, tskIDLE_PRIORITY + 4U};
constexpr TaskConfig kMonitorTask   {"Monitor",   256U, tskIDLE_PRIORITY + 3U};
constexpr TaskConfig kClimateTask   {"Climate",   160U, tskIDLE_PRIORITY + 2U};
constexpr TaskConfig kButtonTask    {"Buttons",   160U, tskIDLE_PRIORITY + 2U};
constexpr TaskConfig kAlarmTask     {"Alarm",     128U, tskIDLE_PRIORITY + 2U};
constexpr TaskConfig kDisplayTask   {"Display",   256U, tskIDLE_PRIORITY + 1U};
constexpr TaskConfig kLoggerTask    {"Logger",    256U, tskIDLE_PRIORITY + 1U};

constexpr UBaseType_t kMonitorQueueLength = 6U;
constexpr UBaseType_t kRawQueueLength     = 32U;

// ============================================================================
//  RTOS objects + shared data
// ============================================================================
SemaphoreHandle_t g_i2cMutex    = nullptr;
SemaphoreHandle_t g_statusMutex = nullptr;
QueueHandle_t     g_monitorQueue = nullptr;
QueueHandle_t     g_rawQueue     = nullptr;

TaskHandle_t g_handles[7] = {};

Status             g_status;        // guarded by g_statusMutex
HealthAnalyzer     g_analyzer;      // owned by MonitorTask only
ml::FeatureExtractor g_extractor;   // owned by VibrationTask only (600 B, kept off the stack)
uart::Usart*       g_uart   = nullptr;
bool               g_oledOk = false;

Status readStatus() {
    Status s;
    xSemaphoreTake(g_statusMutex, portMAX_DELAY);
    s = g_status;
    xSemaphoreGive(g_statusMutex);
    return s;
}

inline uint32_t nowMs() { return xTaskGetTickCount() * portTICK_PERIOD_MS; }

// ============================================================================
//  VibrationTask - 50 Hz sampling, 1 s windows, feature extraction + ML
// ============================================================================
void vibrationTask(void*) {
    TickType_t lastWake = xTaskGetTickCount();
    uint8_t failures = 0U;

    for (;;) {
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(kVibSamplePeriodMs));

        mpu6050::Sample s;
        xSemaphoreTake(g_i2cMutex, portMAX_DELAY);
        const i2c::Status st = board::imu.read(s);
        xSemaphoreGive(g_i2cMutex);

        if (st != i2c::Status::Ok) {
            g_extractor.reset();
            if (++failures >= kVibFailLimit) {
                failures = 0U;
                MonitorEvent e{};
                e.type = EventType::VibrationError;
                xQueueSend(g_monitorQueue, &e, 0);
                xSemaphoreTake(g_i2cMutex, portMAX_DELAY);
                (void)board::imu.init();              // try to recover the sensor
                xSemaphoreGive(g_i2cMutex);
            }
            continue;
        }
        failures = 0U;

        if (kStreamRawSamples) {
            const RawSample r{ static_cast<int16_t>(s.ax * 1000.0f),
                               static_cast<int16_t>(s.ay * 1000.0f),
                               static_cast<int16_t>(s.az * 1000.0f) };
            xQueueSend(g_rawQueue, &r, 0);             // drop if logger is behind
        }

        if (g_extractor.push(s.ax, s.ay, s.az)) {
            MonitorEvent e{};
            e.type = EventType::Vibration;
            g_extractor.compute(e.vib.features);
            ml::VibrationModel::predict(e.vib.features, e.vib.prediction);
            xQueueSend(g_monitorQueue, &e, pdMS_TO_TICKS(kVibSamplePeriodMs));
        }
    }
}

// ============================================================================
//  ClimateTask - DHT11 every 2 s
// ============================================================================
void climateTask(void*) {
    for (;;) {
        board::dht.beginRead();
        vTaskDelay(pdMS_TO_TICKS(dht11::timing::kStartLowMs));   // CPU free during start pulse

        dht11::Reading r{};
        taskENTER_CRITICAL();                                     // ~4 ms of us timing
        const dht11::Status st = board::dht.finishRead(r);
        taskEXIT_CRITICAL();

        MonitorEvent e{};
        if (st == dht11::Status::Ok) {
            e.type = EventType::Climate;
            e.climate.tempC    = r.temperatureC;
            e.climate.humidity = r.humidity;
        } else {
            e.type = EventType::ClimateError;
        }
        xQueueSend(g_monitorQueue, &e, pdMS_TO_TICKS(100));
        vTaskDelay(pdMS_TO_TICKS(kClimatePeriodMs - dht11::timing::kStartLowMs));
    }
}

// ============================================================================
//  ButtonTask - debounce, short / long press -> monitor queue
// ============================================================================
void buttonTask(void*) {
    struct Entry { button::Button* btn; ButtonId id; };
    const Entry buttons[] = {
        { &board::btnRun,  ButtonId::Run  },
        { &board::btnAck,  ButtonId::Ack  },
        { &board::btnMode, ButtonId::Mode },
    };
    TickType_t lastWake = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(kButtonPeriodMs));
        const uint32_t t = nowMs();
        for (const Entry& b : buttons) {
            const button::Event ev = b.btn->poll(t);
            if (ev != button::Event::None) {
                MonitorEvent e{};
                e.type = EventType::Button;
                e.button.id    = b.id;
                e.button.event = ev;
                xQueueSend(g_monitorQueue, &e, 0);
            }
        }
    }
}

// ============================================================================
//  MonitorTask - the brain: analyzer + machine state machine + actuation
// ============================================================================
class Monitor {
public:
    void handle(const MonitorEvent& e) {
        switch (e.type) {
            case EventType::Vibration:      onVibration(e); break;
            case EventType::VibrationError: onVibrationError(); break;
            case EventType::Climate:        g_analyzer.onClimate(e.climate.tempC, e.climate.humidity); break;
            case EventType::ClimateError:   g_analyzer.onClimateError(); break;
            case EventType::Button:         onButton(e.button.id, e.button.event); break;
        }
        publish();
    }

private:
    MachineState m_state = MachineState::Stopped;
    Assessment   m_last;
    uint8_t      m_warnCount  = 0U;
    uint8_t      m_critCount  = 0U;
    uint8_t      m_clearCount = 0U;
    bool         m_muted = false;
    bool         m_imuOk = true;
    Page         m_page  = Page::Overview;
    ml::Features m_features{};

    bool machineRunning() const {
        return (m_state == MachineState::Calibrating) || (m_state == MachineState::Running)
            || (m_state == MachineState::Warning);
    }

    void setState(MachineState s) {
        if (s == m_state) { return; }
        m_state = s;
        m_warnCount = m_critCount = m_clearCount = 0U;
        switch (s) {
            case MachineState::Calibrating:
            case MachineState::Running: board::machineOn(kMotorNominalPermille); break;
            case MachineState::Warning: board::machineOn(kMotorDeratePermille);  m_muted = false; break;
            case MachineState::Tripped:
            case MachineState::Fault:   board::machineOff(); m_muted = false; break;
            case MachineState::Stopped: board::machineOff(); break;
        }
    }

    void onVibration(const MonitorEvent& e) {
        m_imuOk    = true;
        m_features = e.vib.features;
        g_analyzer.onVibration(e.vib.features, e.vib.prediction, machineRunning());
        m_last = g_analyzer.assess();

        if (!machineRunning()) { return; }

        // Critical -> trip (also during calibration: safety first)
        m_critCount = (m_last.severity == Severity::Critical) ? (m_critCount + 1U) : 0U;
        if (m_critCount >= kCritPersistence) { setState(MachineState::Tripped); return; }

        if (m_state == MachineState::Calibrating) {
            if (g_analyzer.isCalibrated() && !g_analyzer.isCalibrating()) {
                setState(MachineState::Running);
            }
            return;
        }

        if (m_last.severity != Severity::Ok) {
            m_clearCount = 0U;
            if ((m_state == MachineState::Running) && (++m_warnCount >= kWarnPersistence)) {
                setState(MachineState::Warning);
            }
        } else {
            m_warnCount = 0U;
            if ((m_state == MachineState::Warning) && (++m_clearCount >= kClearPersistence)) {
                setState(MachineState::Running);
            }
        }
    }

    void onVibrationError() {
        m_imuOk = false;
        setState(MachineState::Fault);
    }

    void onButton(ButtonId id, button::Event ev) {
        switch (id) {
            case ButtonId::Run:
                if (ev != button::Event::ShortPress) { break; }
                if (m_state == MachineState::Stopped) {
                    if (g_analyzer.isCalibrated()) {
                        setState(MachineState::Running);
                    } else {
                        g_analyzer.startCalibration();
                        setState(MachineState::Calibrating);
                    }
                } else if (machineRunning()) {
                    setState(MachineState::Stopped);
                }
                break;

            case ButtonId::Ack:
                if (ev == button::Event::LongPress) {
                    if (machineRunning()) {                 // re-learn the healthy baseline
                        g_analyzer.startCalibration();
                        setState(MachineState::Calibrating);
                    }
                } else {
                    m_muted = true;
                    const bool tripCleared = (m_state == MachineState::Tripped)
                                          && (m_last.severity != Severity::Critical);
                    const bool faultCleared = (m_state == MachineState::Fault) && m_imuOk;
                    if (tripCleared || faultCleared) { setState(MachineState::Stopped); }
                }
                break;

            case ButtonId::Mode:
                if (ev == button::Event::ShortPress) {
                    m_page = static_cast<Page>((static_cast<uint8_t>(m_page) + 1U)
                                               % static_cast<uint8_t>(Page::Count));
                }
                break;
        }
    }

    void publish() {
        xSemaphoreTake(g_statusMutex, portMAX_DELAY);
        Status& s = g_status;
        s.state       = m_state;
        s.severity    = m_last.severity;
        s.reasons     = m_last.reasons;
        s.health      = m_last.health;
        s.ttfSeconds  = m_last.ttfSeconds;
        s.trendPerMin = m_last.trendPerMin;
        s.rmsG        = g_analyzer.rmsSmoothedG();
        s.peakG       = m_features.peakG;
        s.crest       = m_features.crest;
        s.baselineG   = g_analyzer.baselineG();
        s.warnG       = g_analyzer.rmsWarnG();
        s.critG       = g_analyzer.rmsCritG();
        for (uint32_t c = 0; c < ml::kNumClasses; ++c) {
            s.prob[c] = g_analyzer.probability(static_cast<ml::Condition>(c));
        }
        s.condition    = g_analyzer.condition();
        s.tempC        = g_analyzer.tempC();
        s.humidity     = g_analyzer.humidity();
        s.climateValid = g_analyzer.climateValid();
        s.calibrated   = g_analyzer.isCalibrated();
        s.calibPct     = g_analyzer.calibrationPercent();
        s.muted        = m_muted;
        s.imuOk        = m_imuOk;
        s.page         = m_page;
        s.uptimeS      = nowMs() / 1000U;
        xSemaphoreGive(g_statusMutex);
    }
};

Monitor g_monitor;

void monitorTask(void*) {
    board::machineOff();
    MonitorEvent e;
    for (;;) {
        if (xQueueReceive(g_monitorQueue, &e, portMAX_DELAY) == pdPASS) {
            g_monitor.handle(e);
        }
    }
}

// ============================================================================
//  AlarmTask - RGB LED colour/blink + buzzer pattern per state
// ============================================================================
void alarmTask(void*) {
    uint32_t tick = 0U;
    TickType_t lastWake = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(kAlarmPeriodMs));
        ++tick;
        const Status s = readStatus();
        const bool blinkSlow = ((tick / 10U) % 2U) == 0U;   // 500 ms
        const bool blinkFast = ((tick / 5U)  % 2U) == 0U;   // 250 ms
        const bool chirp     = (tick % 40U) < 2U;            // 100 ms every 2 s

        rgb::Color color = rgb::Color::Off;
        bool sound = false;
        switch (s.state) {
            case MachineState::Stopped:     color = rgb::Color::Blue; break;
            case MachineState::Calibrating: color = blinkSlow ? rgb::Color::Blue : rgb::Color::Off; break;
            case MachineState::Running:     color = rgb::Color::Green; break;
            case MachineState::Warning:     color = rgb::Color::Yellow; sound = chirp; break;
            case MachineState::Tripped:     color = blinkFast ? rgb::Color::Red : rgb::Color::Off;
                                            sound = blinkFast; break;
            case MachineState::Fault:       color = blinkFast ? rgb::Color::Magenta : rgb::Color::Off;
                                            sound = blinkFast; break;
        }
        board::statusLed.set(color);
        board::alarmBuzzer.set(sound && !s.muted);
        if ((tick % 10U) == 0U) { board::kHeartbeatPin.toggle(); }   // scheduler alive
    }
}

// ============================================================================
//  DisplayTask - 3 pages on the SSD1306, flushed page-by-page
// ============================================================================
const char* shortCondition(ml::Condition c) {
    switch (c) {
        case ml::Condition::Healthy:  return "OK";
        case ml::Condition::Moderate: return "MOD";
        case ml::Condition::Severe:   return "SEV";
    }
    return "?";
}

void drawHeader(const char* title, const Status& s) {
    ssd1306::Ssd1306& d = board::oled;
    d.fillRect(0, 0, ssd1306::kWidth, 9);
    d.drawString(1, 1, title, 1U, ssd1306::Color::Black);
    text::Buffer<6> p;
    p.add(static_cast<int32_t>(s.page) + 1).add('/').add(static_cast<int32_t>(Page::Count));
    d.drawString(static_cast<int16_t>(ssd1306::kWidth - ssd1306::Ssd1306::textWidth(p.c_str()) - 1), 1,
                 p.c_str(), 1U, ssd1306::Color::Black);
}

void drawOverview(const Status& s) {
    ssd1306::Ssd1306& d = board::oled;
    drawHeader(stateName(s.state), s);

    d.drawString(0, 14, "Health");
    text::Buffer<8> h;
    h.add(static_cast<int32_t>(s.health + 0.5f)).add('%');
    d.drawString(60, 11, h.c_str(), 2U);
    d.drawBar(0, 29, ssd1306::kWidth, 8, static_cast<uint8_t>(s.health + 0.5f));

    text::Buffer<24> l1;
    l1.add("Vib ").add(static_cast<int32_t>(s.rmsG * 1000.0f + 0.5f)).add("mg ML:").add(shortCondition(s.condition));
    d.drawString(0, 40, l1.c_str());

    text::Buffer<24> l2;
    l2.add("T ");
    if (s.climateValid) { l2.addFixed(s.tempC, 1U).add('C'); } else { l2.add("--"); }
    l2.add(" TTF ").addDuration(s.ttfSeconds);
    d.drawString(0, 49, l2.c_str());

    text::Buffer<24> hint;
    switch (s.state) {
        case MachineState::Stopped:     hint.add("RUN = start"); break;
        case MachineState::Calibrating: hint.add("Learning ").add(static_cast<int32_t>(s.calibPct)).add('%'); break;
        case MachineState::Running:     hint.add("MODE = details"); break;
        case MachineState::Warning:     hint.add(s.muted ? "Derated, muted" : "ACK = mute"); break;
        case MachineState::Tripped:     hint.add("ACK = reset trip"); break;
        case MachineState::Fault:       hint.add("IMU fault! ACK"); break;
    }
    d.drawString(0, 57, hint.c_str());
}

void drawVibration(const Status& s) {
    ssd1306::Ssd1306& d = board::oled;
    drawHeader("VIBRATION", s);

    text::Buffer<24> l;
    l.add("RMS ").addFixed(s.rmsG * 1000.0f, 1U).add(" mg");
    d.drawString(0, 12, l.c_str());

    l.clear();
    l.add("Peak ").add(static_cast<int32_t>(s.peakG * 1000.0f)).add(" CF ").addFixed(s.crest, 1U);
    d.drawString(0, 21, l.c_str());

    l.clear();
    if (s.calibrated) {
        l.add("B").add(static_cast<int32_t>(s.baselineG * 1000.0f))
         .add(" W").add(static_cast<int32_t>(s.warnG * 1000.0f))
         .add(" C").add(static_cast<int32_t>(s.critG * 1000.0f));
    } else {
        l.add("Baseline: not learned");
    }
    d.drawString(0, 30, l.c_str());

    l.clear();
    l.add("ML ").add(ml::conditionName(s.condition));
    d.drawString(0, 39, l.c_str());

    l.clear();
    l.add("H").add(static_cast<int32_t>(s.prob[0] * 100.0f + 0.5f), 3U)
     .add(" M").add(static_cast<int32_t>(s.prob[1] * 100.0f + 0.5f), 3U)
     .add(" S").add(static_cast<int32_t>(s.prob[2] * 100.0f + 0.5f), 3U).add('%');
    d.drawString(0, 48, l.c_str());

    l.clear();
    l.add("Trend ").addFixed(s.trendPerMin, 1U).add(" %/min");
    d.drawString(0, 57, l.c_str());
}

void drawThermal(const Status& s) {
    ssd1306::Ssd1306& d = board::oled;
    drawHeader("THERMAL / PREDICT", s);

    text::Buffer<24> l;
    if (s.climateValid) {
        l.addFixed(s.tempC, 1U).add('C');
        d.drawString(0, 12, l.c_str(), 2U);
        l.clear();
        l.add(static_cast<int32_t>(s.humidity + 0.5f)).add("%RH");
        d.drawString(80, 16, l.c_str());
    } else {
        d.drawString(0, 14, "DHT11: no data");
    }

    l.clear();
    l.add("Warn ").add(static_cast<int32_t>(kTempWarningC))
     .add("C Crit ").add(static_cast<int32_t>(kTempCriticalC)).add('C');
    d.drawString(0, 30, l.c_str());

    l.clear();
    l.add("Fail in: ").addDuration(s.ttfSeconds);
    d.drawString(0, 39, l.c_str());

    l.clear();
    l.add("Reasons 0x").add(static_cast<int32_t>(s.reasons));
    d.drawString(0, 48, l.c_str());

    l.clear();
    l.add("Uptime ").addDuration(static_cast<int32_t>(s.uptimeS));
    d.drawString(0, 57, l.c_str());
}

void displayTask(void*) {
    TickType_t lastWake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(kDisplayPeriodMs));

        if (!g_oledOk) {                               // hot-plug / late power-up
            xSemaphoreTake(g_i2cMutex, portMAX_DELAY);
            g_oledOk = (board::oled.init() == i2c::Status::Ok);
            xSemaphoreGive(g_i2cMutex);
            if (!g_oledOk) { vTaskDelay(pdMS_TO_TICKS(2000)); continue; }
        }

        const Status s = readStatus();
        board::oled.clear();                           // buffer only - no bus access
        switch (s.page) {
            case Page::Overview:  drawOverview(s);  break;
            case Page::Vibration: drawVibration(s); break;
            case Page::Thermal:   drawThermal(s);   break;
            case Page::Count:     break;
        }

        // One 128-byte page per mutex hold -> MPU6050 waits at most ~3.5 ms
        for (uint8_t p = 0; p < ssd1306::kPages; ++p) {
            xSemaphoreTake(g_i2cMutex, portMAX_DELAY);
            const i2c::Status st = board::oled.flushPage(p);
            xSemaphoreGive(g_i2cMutex);
            if (st != i2c::Status::Ok) { g_oledOk = false; break; }
        }
    }
}

// ============================================================================
//  LoggerTask - USART1: CSV status (1 Hz) or raw samples for training
// ============================================================================
void logStackUsage() {
    text::Buffer<128> l;
    l.add("# free stack (words):");
    for (TaskHandle_t h : g_handles) {
        if (h == nullptr) { continue; }
        l.add(' ').add(pcTaskGetName(h)).add('=')
         .add(static_cast<int32_t>(uxTaskGetStackHighWaterMark(h)));
    }
    l.add(" heap=").add(static_cast<int32_t>(xPortGetFreeHeapSize())).add("\r\n");
    g_uart->sendString(l.c_str());
}

void loggerTask(void*) {
    if (kStreamRawSamples) {
        g_uart->sendString("# raw stream: R,ax_mg,ay_mg,az_mg @ 50 Hz\r\n");
        RawSample r;
        for (;;) {
            if (xQueueReceive(g_rawQueue, &r, portMAX_DELAY) == pdPASS) {
                text::Buffer<32> l;
                l.add("R,").add(int32_t{r.xMg}).add(',').add(int32_t{r.yMg}).add(',').add(int32_t{r.zMg}).add("\r\n");
                g_uart->sendString(l.c_str());
            }
        }
    }

    g_uart->sendString("\r\n# Predictive maintenance - FreeRTOS + TinyML\r\n"
                       "uptime_s,state,health,rms_mg,peak_mg,p_healthy,p_moderate,p_severe,"
                       "temp_c,humidity,ttf_s,reasons\r\n");
    TickType_t lastWake = xTaskGetTickCount();
    uint32_t n = 0U;
    for (;;) {
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(kLoggerPeriodMs));
        const Status s = readStatus();
        text::Buffer<128> l;
        l.add(static_cast<int32_t>(s.uptimeS)).add(',')
         .add(stateName(s.state)).add(',')
         .addFixed(s.health, 1U).add(',')
         .addFixed(s.rmsG * 1000.0f, 1U).add(',')
         .addFixed(s.peakG * 1000.0f, 1U).add(',')
         .addFixed(s.prob[0], 3U).add(',')
         .addFixed(s.prob[1], 3U).add(',')
         .addFixed(s.prob[2], 3U).add(',')
         .addFixed(s.tempC, 1U).add(',')
         .addFixed(s.humidity, 0U).add(',')
         .add(s.ttfSeconds).add(',')
         .add(static_cast<int32_t>(s.reasons)).add("\r\n");
        g_uart->sendString(l.c_str());
        if ((++n % 30U) == 0U) { logStackUsage(); }
    }
}

bool create(TaskFunction_t fn, const TaskConfig& cfg, TaskHandle_t* handle) {
    return xTaskCreate(fn, cfg.name, cfg.stackWords, nullptr, cfg.priority, handle) == pdPASS;
}

} // namespace


// ============================================================================
//  Public API
// ============================================================================
const char* stateName(MachineState s) {
    switch (s) {
        case MachineState::Stopped:     return "STOPPED";
        case MachineState::Calibrating: return "LEARNING";
        case MachineState::Running:     return "NORMAL";
        case MachineState::Warning:     return "WARNING";
        case MachineState::Tripped:     return "TRIPPED";
        case MachineState::Fault:       return "FAULT";
    }
    return "?";
}

bool createTasks(bool imuOk, bool oledOk) {
    g_oledOk = oledOk;
    g_status.imuOk = imuOk;

    g_uart = new (uart::Instance::Usart1) uart::Usart(uart::Instance::Usart1);
    g_uart->setBaudRateRaw(kUartBaud);

    g_i2cMutex     = xSemaphoreCreateMutex();      // priority inheritance
    g_statusMutex  = xSemaphoreCreateMutex();
    g_monitorQueue = xQueueCreate(kMonitorQueueLength, sizeof(MonitorEvent));
    if (kStreamRawSamples) { g_rawQueue = xQueueCreate(kRawQueueLength, sizeof(RawSample)); }

    if (!g_i2cMutex || !g_statusMutex || !g_monitorQueue || (kStreamRawSamples && !g_rawQueue)) {
        return false;
    }
    vQueueAddToRegistry(g_monitorQueue, "monitorQ");   // visible in the debugger
    vQueueAddToRegistry(g_i2cMutex, "i2cMutex");

    return create(vibrationTask, kVibrationTask, &g_handles[0])
        && create(monitorTask,   kMonitorTask,   &g_handles[1])
        && create(climateTask,   kClimateTask,   &g_handles[2])
        && create(buttonTask,    kButtonTask,    &g_handles[3])
        && create(alarmTask,     kAlarmTask,     &g_handles[4])
        && create(displayTask,   kDisplayTask,   &g_handles[5])
        && create(loggerTask,    kLoggerTask,    &g_handles[6]);
}

} // namespace app
