/*
 * actuators.h
 *
 *  Small output / input device drivers built on gpio::Pin and tim::Timer:
 *    - relay::Relay        machine power on / off (active-low modules supported)
 *    - buzzer::Buzzer      active buzzer
 *    - rgb::RgbLed         common-cathode or common-anode RGB LED
 *    - button::Button      debounced push button with long-press detection
 *    - l293d::MotorDriver  one H-bridge channel of an L293D: EN = PWM, IN1/IN2 = direction
 *
 *  All constructors are constexpr (they only store pin numbers) so the
 *  objects can be global; the hardware is touched in init().
 */

#ifndef INC_ACTUATORS_H_
#define INC_ACTUATORS_H_

#include "gpio.h"
#include "timer.h"
#include <cstdint>

// ============================================================================
//  Relay
// ============================================================================
namespace relay {

class Relay {
public:
    constexpr Relay(gpio::Pin pin, gpio::ActiveLevel active = gpio::ActiveLevel::High)
        : m_pin(pin), m_active(active) {}

    /// Configure the pin and make sure the relay starts OFF (fail-safe)
    void init() const {
        off();
        m_pin.init(gpio::Mode::OutputPushPull2MHz);
        off();
    }
    void on()  const { m_pin.write(m_active == gpio::ActiveLevel::High); }
    void off() const { m_pin.write(m_active != gpio::ActiveLevel::High); }
    void set(bool energised) const { energised ? on() : off(); }
    bool isOn() const { return m_pin.readOutput() == (m_active == gpio::ActiveLevel::High); }

private:
    gpio::Pin         m_pin;
    gpio::ActiveLevel m_active;
};

} // namespace relay


// ============================================================================
//  Buzzer (active - has its own oscillator)
// ============================================================================
namespace buzzer {

class Buzzer {
public:
    constexpr Buzzer(gpio::Pin pin, gpio::ActiveLevel active = gpio::ActiveLevel::High)
        : m_pin(pin), m_active(active) {}

    void init() const { m_pin.init(gpio::Mode::OutputPushPull2MHz); off(); }
    void on()   const { m_pin.write(m_active == gpio::ActiveLevel::High); }
    void off()  const { m_pin.write(m_active != gpio::ActiveLevel::High); }
    void set(bool sound) const { sound ? on() : off(); }

private:
    gpio::Pin         m_pin;
    gpio::ActiveLevel m_active;
};

} // namespace buzzer


// ============================================================================
//  RGB LED
// ============================================================================
namespace rgb {

/// bit 0 = red, bit 1 = green, bit 2 = blue
enum class Color : uint8_t {
    Off     = 0b000U,
    Red     = 0b001U,
    Green   = 0b010U,
    Yellow  = 0b011U,
    Blue    = 0b100U,
    Magenta = 0b101U,
    Cyan    = 0b110U,
    White   = 0b111U
};

enum class Common : uint8_t {
    Cathode,    // LED on when pin is HIGH
    Anode       // LED on when pin is LOW
};

class RgbLed {
public:
    constexpr RgbLed(gpio::Pin r, gpio::Pin g, gpio::Pin b, Common common = Common::Cathode)
        : m_r(r), m_g(g), m_b(b), m_common(common) {}

    void init() const {
        m_r.init(gpio::Mode::OutputPushPull2MHz);
        m_g.init(gpio::Mode::OutputPushPull2MHz);
        m_b.init(gpio::Mode::OutputPushPull2MHz);
        set(Color::Off);
    }

    void set(Color c) const {
        const uint8_t v = static_cast<uint8_t>(c);
        const bool inv  = (m_common == Common::Anode);
        m_r.write(((v & 0b001U) != 0U) != inv);
        m_g.write(((v & 0b010U) != 0U) != inv);
        m_b.write(((v & 0b100U) != 0U) != inv);
    }

private:
    gpio::Pin m_r, m_g, m_b;
    Common    m_common;
};

} // namespace rgb


// ============================================================================
//  Button (polled from a task every few ms)
// ============================================================================
namespace button {

enum class Event : uint8_t {
    None,
    ShortPress,     // released before the long-press time
    LongPress       // fired once while still held
};

class Button {
public:
    static constexpr uint32_t kDebounceMs  = 30U;
    static constexpr uint32_t kLongPressMs = 1500U;

    constexpr Button(gpio::Pin pin, gpio::ActiveLevel active = gpio::ActiveLevel::Low)
        : m_pin(pin), m_active(active) {}

    void init() const {
        m_pin.init(gpio::Mode::InputPull,
                   (m_active == gpio::ActiveLevel::Low) ? gpio::Pull::Up : gpio::Pull::Down);
    }

    bool isPressedRaw() const {
        return m_pin.read() == (m_active == gpio::ActiveLevel::High);
    }

    /// Call periodically with the current time in ms
    Event poll(uint32_t nowMs) {
        const bool raw = isPressedRaw();
        if (raw != m_lastRaw) {                 // input changed: restart debounce
            m_lastRaw  = raw;
            m_changeMs = nowMs;
            return Event::None;
        }
        if ((nowMs - m_changeMs) < kDebounceMs) { return Event::None; }

        if (raw && !m_stable) {                 // debounced press
            m_stable    = true;
            m_pressMs   = nowMs;
            m_longFired = false;
        } else if (!raw && m_stable) {          // debounced release
            m_stable = false;
            if (!m_longFired) { return Event::ShortPress; }
        } else if (raw && m_stable && !m_longFired && ((nowMs - m_pressMs) >= kLongPressMs)) {
            m_longFired = true;
            return Event::LongPress;
        }
        return Event::None;
    }

private:
    gpio::Pin         m_pin;
    gpio::ActiveLevel m_active;
    bool              m_lastRaw   = false;
    bool              m_stable    = false;
    bool              m_longFired = false;
    uint32_t          m_changeMs  = 0U;
    uint32_t          m_pressMs   = 0U;
};

} // namespace button


// ============================================================================
//  L293D motor driver (one channel)
// ============================================================================
namespace l293d {

enum class Direction : uint8_t {
    Forward,
    Reverse
};

class MotorDriver {
public:
    static constexpr uint32_t kPwmFrequencyHz = 1'000U;
    static constexpr uint32_t kPwmTickHz      = 1'000'000U;   // 1 us resolution
    static constexpr uint16_t kPwmPeriodTicks = static_cast<uint16_t>(kPwmTickHz / kPwmFrequencyHz);

    constexpr MotorDriver(gpio::Pin in1, gpio::Pin in2, gpio::Pin enable,
                          tim::Instance pwmTimer, tim::Channel pwmChannel)
        : m_in1(in1), m_in2(in2), m_en(enable), m_timer(pwmTimer), m_channel(pwmChannel) {}

    void init() const {
        m_in1.init(gpio::Mode::OutputPushPull2MHz);
        m_in2.init(gpio::Mode::OutputPushPull2MHz);
        m_en.init(gpio::Mode::AfPushPull50MHz);
        tim::Timer* t = new (m_timer) tim::Timer(m_timer);
        t->configurePwm(m_channel);
        t->startTimeBase(kPwmTickHz, static_cast<uint16_t>(kPwmPeriodTicks - 1U));
        coast();
    }

    /// speed in per-mille (0..1000)
    void run(Direction dir, uint16_t speedPermille) const {
        m_in1.write(dir == Direction::Forward);
        m_in2.write(dir == Direction::Reverse);
        tim::get(m_timer)->setDutyPermille(m_channel, speedPermille);
    }

    /// Both inputs low, EN high -> motor terminals shorted (fast stop)
    void brake() const {
        m_in1.reset(); m_in2.reset();
        tim::get(m_timer)->setDutyPermille(m_channel, 1000U);
    }

    /// EN low -> outputs high-impedance (motor spins down freely)
    void coast() const {
        tim::get(m_timer)->setDutyPermille(m_channel, 0U);
        m_in1.reset(); m_in2.reset();
    }

private:
    gpio::Pin     m_in1, m_in2, m_en;
    tim::Instance m_timer;
    tim::Channel  m_channel;
};

} // namespace l293d

#endif /* INC_ACTUATORS_H_ */
