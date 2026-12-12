/*
 * gpio.h
 *
 *  STM32F103 GPIO driver using modern C++ features:
 *    - enum class for type-safe configuration
 *    - constexpr for compile-time bit positions and masks
 *    - namespace for encapsulation
 *    - Memory-mapped class via placement operator new
 *
 *  Two levels:
 *    gpio::Port  - the register block itself (mapped at the port base address)
 *    gpio::Pin   - a lightweight (port, pin) handle used by all device drivers
 */

#ifndef INC_GPIO_H_
#define INC_GPIO_H_

#include "main.h"
#include <cstdint>
#include <cstddef>

namespace gpio {

// ============================================================================
//  Constexpr register-bit definitions
// ============================================================================
namespace reg {

// ---- CRL / CRH : 4 bits per pin  [CNF1 CNF0 MODE1 MODE0] -------------------
constexpr uint32_t kBitsPerPin   = 4U;
constexpr uint32_t kPinCfgMask   = 0xFU;
constexpr uint8_t  kPinsPerCrReg = 8U;

// ---- RCC APB2 clock enable bits (unique names to avoid CMSIS macro clash) --
constexpr uint32_t kRccAfioEn = (1U << 0);
constexpr uint32_t kRccIopaEn = (1U << 2);
constexpr uint32_t kRccIopbEn = (1U << 3);
constexpr uint32_t kRccIopcEn = (1U << 4);

// ---- AFIO MAPR : SWJ_CFG [26:24] ------------------------------------------
constexpr uint32_t kMaprSwjCfgPos     = 24U;
constexpr uint32_t kMaprSwjCfgMsk     = (0x7U << kMaprSwjCfgPos);
constexpr uint32_t kMaprSwjJtagDisable = (0x2U << kMaprSwjCfgPos); // SWD on, JTAG off

} // namespace reg


// ============================================================================
//  Enum classes
// ============================================================================

/// GPIO port instance (value = base address)
enum class Instance : uint32_t {
    PortA = 0x40010800U,
    PortB = 0x40010C00U,
    PortC = 0x40011000U
};

/// Pin configuration = CNF[1:0]:MODE[1:0] nibble written into CRL/CRH
enum class Mode : uint32_t {
    Analog               = 0x0U,   // CNF=00 MODE=00
    InputFloating        = 0x4U,   // CNF=01 MODE=00
    InputPull            = 0x8U,   // CNF=10 MODE=00 (ODR selects up / down)
    OutputPushPull2MHz   = 0x2U,   // CNF=00 MODE=10
    OutputPushPull50MHz  = 0x3U,   // CNF=00 MODE=11
    OutputOpenDrain2MHz  = 0x6U,   // CNF=01 MODE=10
    OutputOpenDrain50MHz = 0x7U,   // CNF=01 MODE=11
    AfPushPull50MHz      = 0xBU,   // CNF=10 MODE=11
    AfOpenDrain50MHz     = 0xFU    // CNF=11 MODE=11
};

/// Pull resistor (only meaningful with Mode::InputPull)
enum class Pull : uint8_t {
    None,
    Up,
    Down
};

/// Logic level that means "active" for a device (relay, LED, button ...)
enum class ActiveLevel : uint8_t {
    Low  = 0U,
    High = 1U
};


// ============================================================================
//  Port class - memory-mapped at the hardware base address
// ============================================================================
class Port {
public:
    /// Constructor - enables the port clock (registers are left untouched)
    explicit Port(Instance inst) { enableRccClock(inst); }

    /// Placement new: maps the object at the peripheral base address
    void* operator new(size_t, Instance inst) {
        return reinterpret_cast<void*>(static_cast<uint32_t>(inst));
    }
    void operator delete(void*) {}

    /// Configure one pin (read-modify-write of CRL/CRH - do it before the scheduler runs)
    void configure(uint8_t pin, Mode mode, Pull pull = Pull::None) {
        volatile uint32_t& cr   = (pin < reg::kPinsPerCrReg) ? m_CRL : m_CRH;
        const uint32_t    shift = (pin % reg::kPinsPerCrReg) * reg::kBitsPerPin;
        cr = (cr & ~(reg::kPinCfgMask << shift)) | (static_cast<uint32_t>(mode) << shift);

        if (mode == Mode::InputPull) {
            if (pull == Pull::Up)        { m_BSRR = (1U << pin); }
            else if (pull == Pull::Down) { m_BRR  = (1U << pin); }
        }
    }

    // BSRR / BRR writes are atomic -> safe from any task without a mutex
    void set(uint8_t pin)    { m_BSRR = (1U << pin); }
    void reset(uint8_t pin)  { m_BRR  = (1U << pin); }
    void write(uint8_t pin, bool high) { high ? set(pin) : reset(pin); }
    void toggle(uint8_t pin) {
        // read ODR, then use BSRR/BRR so other pins are never disturbed
        if (m_ODR & (1U << pin)) { reset(pin); } else { set(pin); }
    }
    bool read(uint8_t pin) const       { return (m_IDR & (1U << pin)) != 0U; }
    bool readOutput(uint8_t pin) const { return (m_ODR & (1U << pin)) != 0U; }

    /// Release PB3/PB4/PA15 from JTAG (keep SWD for debugging)
    static void disableJtagKeepSwd() {
        RCC->APB2ENR |= reg::kRccAfioEn;
        AFIO->MAPR = (AFIO->MAPR & ~reg::kMaprSwjCfgMsk) | reg::kMaprSwjJtagDisable;
    }

private:
    // -----------------------------------------------------------------------
    //  Hardware registers - layout must match GPIO_TypeDef (7 x 32-bit)
    // -----------------------------------------------------------------------
    volatile uint32_t m_CRL;    // 0x00
    volatile uint32_t m_CRH;    // 0x04
    volatile uint32_t m_IDR;    // 0x08
    volatile uint32_t m_ODR;    // 0x0C
    volatile uint32_t m_BSRR;   // 0x10
    volatile uint32_t m_BRR;    // 0x14
    volatile uint32_t m_LCKR;   // 0x18

    static void enableRccClock(Instance inst) {
        switch (inst) {
            case Instance::PortA: RCC->APB2ENR |= reg::kRccIopaEn; break;
            case Instance::PortB: RCC->APB2ENR |= reg::kRccIopbEn; break;
            case Instance::PortC: RCC->APB2ENR |= reg::kRccIopcEn; break;
        }
        (void)RCC->APB2ENR;  // read-back: clock is running before first access
    }
};


/// Get the mapped port without running the constructor (clock already on)
inline Port* port(Instance inst) {
    return reinterpret_cast<Port*>(static_cast<uint32_t>(inst));
}


// ============================================================================
//  Pin - (port, pin number) handle; constexpr so it can live in board.h
// ============================================================================
class Pin {
public:
    constexpr Pin(Instance inst, uint8_t pin) : m_inst(inst), m_pin(pin) {}

    /// Enable port clock (placement new) and configure the pin
    void init(Mode mode, Pull pull = Pull::None) const {
        Port* p = new (m_inst) Port(m_inst);
        p->configure(m_pin, mode, pull);
    }

    void set() const               { port(m_inst)->set(m_pin); }
    void reset() const             { port(m_inst)->reset(m_pin); }
    void write(bool high) const    { port(m_inst)->write(m_pin, high); }
    void toggle() const            { port(m_inst)->toggle(m_pin); }
    bool read() const              { return port(m_inst)->read(m_pin); }
    bool readOutput() const        { return port(m_inst)->readOutput(m_pin); }

    constexpr Instance instance() const { return m_inst; }
    constexpr uint8_t  number() const   { return m_pin; }

private:
    Instance m_inst;
    uint8_t  m_pin;
};

} // namespace gpio

#endif /* INC_GPIO_H_ */
