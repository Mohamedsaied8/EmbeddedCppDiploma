/*
 * dht11.h
 *
 *  DHT11 temperature / humidity sensor driver (single-wire protocol).
 *
 *  RTOS-friendly two-phase API:
 *      dht.beginRead();          // pulls the line low (start signal)
 *      vTaskDelay(20 ms);        // >= 18 ms - the CPU is free meanwhile
 *      taskENTER_CRITICAL();
 *      status = dht.finishRead(r);   // ~4 ms of us-accurate bit timing
 *      taskEXIT_CRITICAL();
 *
 *  Timing is measured with a 1 MHz free-running timer (tim::Timer).
 *  The data pin is open-drain with pull-up (most modules have a 10 k on
 *  board), so it can be driven low AND read without switching modes.
 *
 *  Sensor limits: 0..50 C (+-2 C), 20..90 %RH (+-5 %), max 1 reading / s.
 */

#ifndef INC_DHT11_H_
#define INC_DHT11_H_

#include "gpio.h"
#include "timer.h"
#include <cstdint>

namespace dht11 {

// ============================================================================
//  Protocol timing (microseconds)
// ============================================================================
namespace timing {
constexpr uint16_t kResponseTimeoutUs = 100U;   // each response / bit phase
constexpr uint16_t kBitOneThresholdUs = 45U;    // high 26-28 us = 0, 70 us = 1
constexpr uint32_t kStartLowMs        = 20U;    // datasheet: >= 18 ms
constexpr uint32_t kMinIntervalMs     = 1100U;  // datasheet: >= 1 s
} // namespace timing

enum class Status : uint8_t {
    Ok,
    NoResponse,     // sensor did not pull the line low after start
    Timeout,        // a bit took too long
    Checksum        // data corrupted
};

struct Reading {
    float temperatureC;
    float humidity;
};


// ============================================================================
//  Driver class
// ============================================================================
class Dht11 {
public:
    constexpr Dht11(gpio::Pin data, tim::Instance usTimer)
        : m_pin(data), m_timer(usTimer) {}

    /// Configure the pin (open-drain, released). Timer must run at 1 MHz.
    void init() const {
        m_pin.init(gpio::Mode::OutputOpenDrain50MHz);
        m_pin.set();
    }

    /// Phase 1: start signal (pull low). Caller waits timing::kStartLowMs.
    void beginRead() const { m_pin.reset(); }

    /// Phase 2: release the line and decode 40 bits. Timing critical!
    Status finishRead(Reading& out) const;

private:
    /// Wait while the line == level. Returns elapsed us, or -1 on timeout.
    int32_t waitWhile(bool level, uint16_t timeoutUs) const;

    gpio::Pin     m_pin;
    tim::Instance m_timer;
};

} // namespace dht11

#endif /* INC_DHT11_H_ */
