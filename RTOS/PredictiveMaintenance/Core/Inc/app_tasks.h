/*
 * app_tasks.h
 *
 *  FreeRTOS application: task / queue / mutex layout
 *
 *   VibrationTask (prio 4, 50 Hz) --+                          +--> DisplayTask (1)
 *     MPU6050 -> features -> ML     |    monitorQueue           |     OLED, 3 pages
 *   ClimateTask   (prio 2, 0.5 Hz) -+--> [MonitorEvent] --> MonitorTask (3) --> Status
 *     DHT11                         |    (single queue)        |  analyzer +   (mutex)
 *   ButtonTask    (prio 2, 100 Hz) -+                          |  state machine
 *     RUN / ACK / MODE                                         |  relay + motor
 *                                                              +--> AlarmTask (2)
 *   i2cMutex : MPU6050 and OLED share I2C1                     |     RGB + buzzer
 *   statusMutex : snapshot written by Monitor, read by others  +--> LoggerTask (1)
 *                                                                    USART1 CSV
 */

#ifndef INC_APP_TASKS_H_
#define INC_APP_TASKS_H_

#include <cstdint>
#include "health_analyzer.h"

namespace app {

enum class MachineState : uint8_t {
    Stopped,        // machine off, waiting for RUN
    Calibrating,    // running, learning the healthy vibration baseline
    Running,        // normal operation
    Warning,        // degraded: derated speed, operator alerted
    Tripped,        // critical: machine stopped, latched until ACK
    Fault           // vibration sensor lost: machine stopped (fail-safe)
};

const char* stateName(MachineState s);

enum class Page : uint8_t {
    Overview,
    Vibration,
    Thermal,
    Count
};

/// Snapshot shared with display / alarm / logger (protected by a mutex)
struct Status {
    MachineState  state       = MachineState::Stopped;
    Severity      severity    = Severity::Ok;
    uint16_t      reasons     = reason::kNone;
    float         health      = 100.0f;
    int32_t       ttfSeconds  = -1;
    float         trendPerMin = 0.0f;

    float         rmsG        = 0.0f;
    float         peakG       = 0.0f;
    float         crest       = 0.0f;
    float         baselineG   = 0.0f;
    float         warnG       = 0.0f;
    float         critG       = 0.0f;
    float         prob[ml::kNumClasses] = {1.0f, 0.0f, 0.0f};
    ml::Condition condition   = ml::Condition::Healthy;

    float         tempC       = 0.0f;
    float         humidity    = 0.0f;
    bool          climateValid = false;

    bool          calibrated  = false;
    uint8_t       calibPct    = 0U;
    bool          muted       = false;
    bool          imuOk       = false;
    Page          page        = Page::Overview;
    uint32_t      uptimeS     = 0U;
};

/// Create RTOS objects and all tasks. Returns false if out of heap.
bool createTasks(bool imuOk, bool oledOk);

} // namespace app

#endif /* INC_APP_TASKS_H_ */
