/*
 * i2c.h
 *
 *  STM32F103 I2C master driver (polling, with timeouts) using modern C++:
 *    - enum class for type-safe configuration and status codes
 *    - constexpr for compile-time bit positions, masks and CCR/TRISE values
 *    - namespace for encapsulation
 *    - Memory-mapped class via placement operator new
 *
 *  The receive path follows the RM0008 "method 2" sequences for 1, 2 and
 *  N > 2 bytes (BTF based), so it is robust even if the RTOS pre-empts the
 *  calling task in the middle of a transfer.
 *
 *  NOTE: the driver is NOT thread-safe by itself. When several tasks share
 *  one bus (here: MPU6050 + SSD1306 on I2C1) guard every transaction with a
 *  mutex - see app_tasks.cpp.
 */

#ifndef INC_I2C_H_
#define INC_I2C_H_

#include "main.h"
#include "gpio.h"
#include <cstdint>
#include <cstddef>

namespace i2c {

// ============================================================================
//  Constexpr register-bit definitions
// ============================================================================
namespace reg {

// ---- CR1 -------------------------------------------------------------------
constexpr uint32_t CR1_PE    = (1U << 0);    // Peripheral enable
constexpr uint32_t CR1_START = (1U << 8);    // Start generation
constexpr uint32_t CR1_STOP  = (1U << 9);    // Stop generation
constexpr uint32_t CR1_ACK   = (1U << 10);   // Acknowledge enable
constexpr uint32_t CR1_POS   = (1U << 11);   // ACK / PEC position
constexpr uint32_t CR1_SWRST = (1U << 15);   // Software reset

// ---- CR2 -------------------------------------------------------------------
constexpr uint32_t CR2_FREQ_Msk = 0x3FU;     // Peripheral clock in MHz

// ---- SR1 -------------------------------------------------------------------
constexpr uint32_t SR1_SB    = (1U << 0);    // Start bit generated
constexpr uint32_t SR1_ADDR  = (1U << 1);    // Address sent / matched
constexpr uint32_t SR1_BTF   = (1U << 2);    // Byte transfer finished
constexpr uint32_t SR1_RXNE  = (1U << 6);    // Data register not empty
constexpr uint32_t SR1_TXE   = (1U << 7);    // Data register empty
constexpr uint32_t SR1_BERR  = (1U << 8);    // Bus error
constexpr uint32_t SR1_ARLO  = (1U << 9);    // Arbitration lost
constexpr uint32_t SR1_AF    = (1U << 10);   // Acknowledge failure

// ---- SR2 -------------------------------------------------------------------
constexpr uint32_t SR2_BUSY  = (1U << 1);

// ---- CCR -------------------------------------------------------------------
constexpr uint32_t CCR_FS    = (1U << 15);   // Fast mode
constexpr uint32_t CCR_DUTY  = (1U << 14);   // Fast mode duty 16/9

// ---- RCC -------------------------------------------------------------------
constexpr uint32_t kRccI2c1En = (1U << 21);  // APB1ENR
constexpr uint32_t kRccI2c2En = (1U << 22);
constexpr uint32_t kRccI2c1Rst = (1U << 21); // APB1RSTR
constexpr uint32_t kRccI2c2Rst = (1U << 22);

} // namespace reg


// ============================================================================
//  Compile-time constants
// ============================================================================
constexpr uint32_t kPeripheralClock = 8'000'000U;   // APB1 = HSI 8 MHz
constexpr uint32_t kTimeoutLoops    = 20'000U;      // ~10 ms @ 8 MHz per wait


// ============================================================================
//  Enum classes
// ============================================================================

/// I2C instance (value = base address)
enum class Instance : uint32_t {
    I2c1 = 0x40005400U,     // SCL = PB6,  SDA = PB7
    I2c2 = 0x40005800U      // SCL = PB10, SDA = PB11
};

/// Bus speed
enum class Speed : uint32_t {
    Standard100k = 100'000U,
    Fast400k     = 400'000U
};

/// Result of every bus operation
enum class Status : uint8_t {
    Ok,
    Nack,        // slave did not acknowledge (wrong address / not present)
    Timeout,     // a flag never came - bus stuck or slave stretching forever
    BusBusy,     // BUSY flag stuck before START
    BusError     // BERR / ARLO
};


// ============================================================================
//  Compile-time helpers
// ============================================================================

/// CCR value: standard mode Thigh = Tlow = CCR * Tpclk
///            fast mode (duty 2) Thigh + Tlow = 3 * CCR * Tpclk
constexpr uint32_t computeCCR(Speed speed, uint32_t pclk = kPeripheralClock) {
    return (speed == Speed::Standard100k)
        ? (pclk / (2U * static_cast<uint32_t>(speed)))
        : (reg::CCR_FS | ((pclk + 3U * static_cast<uint32_t>(speed) - 1U)
                          / (3U * static_cast<uint32_t>(speed))));   // round up -> <= 400 kHz
}

/// TRISE = max rise time / Tpclk + 1   (1000 ns standard, 300 ns fast)
constexpr uint32_t computeTRISE(Speed speed, uint32_t pclk = kPeripheralClock) {
    return (speed == Speed::Standard100k)
        ? ((pclk / 1'000'000U) + 1U)
        : (((pclk / 1'000'000U) * 300U) / 1000U + 1U);
}

static_assert(computeCCR(Speed::Standard100k) == 40U, "100 kHz @ 8 MHz -> CCR 40");
static_assert((computeCCR(Speed::Fast400k) & 0xFFFU) == 7U, "~381 kHz @ 8 MHz -> CCR 7");


// ============================================================================
//  I2c class - memory-mapped at the hardware base address
// ============================================================================
class I2c {
public:
    /// Constructor - clock, bus recovery, GPIO, timing, enable
    I2c(Instance inst, Speed speed = Speed::Fast400k) {
        enableRccClock(inst);
        recoverBus(inst);
        configureGpio(inst);
        resetPeripheral(inst);
        configureTiming(speed);
        m_CR1 |= reg::CR1_PE;
    }

    void* operator new(size_t, Instance inst) {
        return reinterpret_cast<void*>(static_cast<uint32_t>(inst));
    }
    void operator delete(void*) {}

    // -----------------------------------------------------------------------
    //  High-level transfers (7-bit address, NOT shifted)
    // -----------------------------------------------------------------------

    /// Probe: START + address + STOP
    Status isDeviceReady(uint8_t addr7) {
        Status st = beginTransfer(addr7, false);
        stop();
        return st;
    }

    /// Write 'prefix' byte (register / control byte) followed by 'len' data bytes
    Status writeReg(uint8_t addr7, uint8_t prefix, const uint8_t* data, size_t len) {
        Status st = beginTransfer(addr7, false);
        if (st == Status::Ok) { st = sendByte(prefix); }
        for (size_t i = 0; (st == Status::Ok) && (i < len); ++i) {
            st = sendByte(data[i]);
        }
        if (st == Status::Ok) { st = waitSr1(reg::SR1_BTF); }
        stop();
        return finish(st);
    }

    /// Write a single register
    Status writeReg8(uint8_t addr7, uint8_t regAddr, uint8_t value) {
        return writeReg(addr7, regAddr, &value, 1U);
    }

    /// Write register address, repeated START, then read 'len' bytes
    Status readReg(uint8_t addr7, uint8_t regAddr, uint8_t* buf, size_t len) {
        if (len == 0U) { return Status::Ok; }
        Status st = beginTransfer(addr7, false);
        if (st == Status::Ok) { st = sendByte(regAddr); }
        if (st == Status::Ok) { st = waitSr1(reg::SR1_BTF); }
        if (st == Status::Ok) { st = generateStart(); }
        if (st == Status::Ok) { st = sendAddress(addr7, true); }
        if (st == Status::Ok) { st = receive(buf, len); }
        else                  { stop(); }
        return finish(st);
    }

    /// Recover from a hard error: pulse SWRST and re-apply timing
    void reinitialize() {
        const uint32_t cr2 = m_CR2, ccr = m_CCR, trise = m_TRISE;
        m_CR1 |= reg::CR1_SWRST;
        m_CR1 &= ~reg::CR1_SWRST;
        m_CR2 = cr2; m_CCR = ccr; m_TRISE = trise;
        m_CR1 |= reg::CR1_PE;
    }

private:
    // -----------------------------------------------------------------------
    //  Hardware registers - layout must match I2C_TypeDef (9 x 32-bit)
    // -----------------------------------------------------------------------
    volatile uint32_t m_CR1;    // 0x00
    volatile uint32_t m_CR2;    // 0x04
    volatile uint32_t m_OAR1;   // 0x08
    volatile uint32_t m_OAR2;   // 0x0C
    volatile uint32_t m_DR;     // 0x10
    volatile uint32_t m_SR1;    // 0x14
    volatile uint32_t m_SR2;    // 0x18
    volatile uint32_t m_CCR;    // 0x1C
    volatile uint32_t m_TRISE;  // 0x20

    // -----------------------------------------------------------------------
    //  Low-level steps
    // -----------------------------------------------------------------------
    Status waitSr1(uint32_t flag) {
        for (uint32_t t = kTimeoutLoops; t != 0U; --t) {
            const uint32_t sr1 = m_SR1;
            if (sr1 & reg::SR1_AF)                      { m_SR1 = ~reg::SR1_AF; return Status::Nack; }
            if (sr1 & (reg::SR1_BERR | reg::SR1_ARLO))  { m_SR1 = ~(reg::SR1_BERR | reg::SR1_ARLO);
                                                          return Status::BusError; }
            if (sr1 & flag)                             { return Status::Ok; }
        }
        return Status::Timeout;
    }

    Status waitBusFree() {
        for (uint32_t t = kTimeoutLoops; t != 0U; --t) {
            if ((m_SR2 & reg::SR2_BUSY) == 0U) { return Status::Ok; }
        }
        return Status::BusBusy;
    }

    void waitStopCleared() {
        for (uint32_t t = kTimeoutLoops; (t != 0U) && (m_CR1 & reg::CR1_STOP); --t) {}
    }

    Status generateStart() {
        m_CR1 |= reg::CR1_START;
        return waitSr1(reg::SR1_SB);
    }

    Status sendAddress(uint8_t addr7, bool read) {
        m_DR = static_cast<uint32_t>((addr7 << 1) | (read ? 1U : 0U));
        return waitSr1(reg::SR1_ADDR);
    }

    /// Reading SR1 then SR2 clears ADDR
    void clearAddr() {
        volatile uint32_t tmp = m_SR1;
        tmp = m_SR2;
        (void)tmp;
    }

    Status beginTransfer(uint8_t addr7, bool read) {
        waitStopCleared();
        Status st = waitBusFree();
        if (st == Status::Ok) { st = generateStart(); }
        if (st == Status::Ok) { st = sendAddress(addr7, read); }
        if (st == Status::Ok) { clearAddr(); }
        return st;
    }

    Status sendByte(uint8_t b) {
        Status st = waitSr1(reg::SR1_TXE);
        if (st == Status::Ok) { m_DR = b; }
        return st;
    }

    void stop() { m_CR1 |= reg::CR1_STOP; }

    Status finish(Status st) {
        waitStopCleared();
        m_CR1 &= ~reg::CR1_POS;
        if ((st == Status::Timeout) || (st == Status::BusError) || (st == Status::BusBusy)) {
            reinitialize();
        }
        return st;
    }

    /// RM0008 master receiver sequences. Short IRQ-off windows protect the
    /// steps that must not be interrupted (errata 2.13.2).
    Status receive(uint8_t* buf, size_t len) {
        Status st = Status::Ok;
        if (len == 1U) {
            m_CR1 &= ~reg::CR1_ACK;
            const uint32_t pm = __get_PRIMASK(); __disable_irq();
            clearAddr();
            m_CR1 |= reg::CR1_STOP;
            __set_PRIMASK(pm);
            st = waitSr1(reg::SR1_RXNE);
            if (st == Status::Ok) { buf[0] = static_cast<uint8_t>(m_DR); }
            return st;
        }
        if (len == 2U) {
            m_CR1 |= reg::CR1_POS | reg::CR1_ACK;
            const uint32_t pm = __get_PRIMASK(); __disable_irq();
            clearAddr();
            m_CR1 &= ~reg::CR1_ACK;
            __set_PRIMASK(pm);
            st = waitSr1(reg::SR1_BTF);
            if (st != Status::Ok) { stop(); return st; }
            const uint32_t pm2 = __get_PRIMASK(); __disable_irq();
            m_CR1 |= reg::CR1_STOP;
            buf[0] = static_cast<uint8_t>(m_DR);
            __set_PRIMASK(pm2);
            buf[1] = static_cast<uint8_t>(m_DR);
            return Status::Ok;
        }
        // len > 2
        m_CR1 |= reg::CR1_ACK;
        clearAddr();
        while (len > 3U) {
            st = waitSr1(reg::SR1_RXNE);
            if (st != Status::Ok) { stop(); return st; }
            *buf++ = static_cast<uint8_t>(m_DR);
            --len;
        }
        // 3 bytes left: N-2 in DR, N-1 in shift register once BTF = 1
        st = waitSr1(reg::SR1_BTF);
        if (st != Status::Ok) { stop(); return st; }
        m_CR1 &= ~reg::CR1_ACK;
        *buf++ = static_cast<uint8_t>(m_DR);                 // N-2
        st = waitSr1(reg::SR1_BTF);
        if (st != Status::Ok) { stop(); return st; }
        const uint32_t pm = __get_PRIMASK(); __disable_irq();
        m_CR1 |= reg::CR1_STOP;
        *buf++ = static_cast<uint8_t>(m_DR);                 // N-1
        __set_PRIMASK(pm);
        st = waitSr1(reg::SR1_RXNE);
        if (st == Status::Ok) { *buf = static_cast<uint8_t>(m_DR); }   // N
        return st;
    }

    void configureTiming(Speed speed) {
        m_CR1 &= ~reg::CR1_PE;
        m_CR2   = (m_CR2 & ~reg::CR2_FREQ_Msk) | (kPeripheralClock / 1'000'000U);
        m_CCR   = computeCCR(speed);
        m_TRISE = computeTRISE(speed);
    }

    // -----------------------------------------------------------------------
    //  Static helpers (clock, pins, reset)
    // -----------------------------------------------------------------------
    static constexpr gpio::Pin sclPin(Instance inst) {
        return (inst == Instance::I2c1) ? gpio::Pin(gpio::Instance::PortB, 6U)
                                        : gpio::Pin(gpio::Instance::PortB, 10U);
    }
    static constexpr gpio::Pin sdaPin(Instance inst) {
        return (inst == Instance::I2c1) ? gpio::Pin(gpio::Instance::PortB, 7U)
                                        : gpio::Pin(gpio::Instance::PortB, 11U);
    }

    static void enableRccClock(Instance inst) {
        RCC->APB2ENR |= gpio::reg::kRccAfioEn;
        RCC->APB1ENR |= (inst == Instance::I2c1) ? reg::kRccI2c1En : reg::kRccI2c2En;
        (void)RCC->APB1ENR;
    }

    static void resetPeripheral(Instance inst) {
        const uint32_t bit = (inst == Instance::I2c1) ? reg::kRccI2c1Rst : reg::kRccI2c2Rst;
        RCC->APB1RSTR |= bit;
        RCC->APB1RSTR &= ~bit;
    }

    static void configureGpio(Instance inst) {
        sclPin(inst).init(gpio::Mode::AfOpenDrain50MHz);
        sdaPin(inst).init(gpio::Mode::AfOpenDrain50MHz);
    }

    /// A slave reset in the middle of a read can hold SDA low forever.
    /// Clock SCL manually up to 9 times until it lets go, then send STOP.
    static void recoverBus(Instance inst) {
        const gpio::Pin scl = sclPin(inst), sda = sdaPin(inst);
        scl.init(gpio::Mode::OutputOpenDrain2MHz);
        sda.init(gpio::Mode::OutputOpenDrain2MHz);
        scl.set(); sda.set();
        busyDelay();
        for (uint8_t i = 0; (i < 9U) && !sda.read(); ++i) {
            scl.reset(); busyDelay();
            scl.set();   busyDelay();
        }
        // STOP condition: SDA low -> high while SCL high
        sda.reset(); busyDelay();
        scl.set();   busyDelay();
        sda.set();   busyDelay();
    }

    static void busyDelay() {
        for (volatile uint32_t i = 0; i < 20U; ++i) {}   // ~5 us @ 8 MHz
    }
};

/// Get an already-constructed bus without touching its registers
inline I2c* get(Instance inst) {
    return reinterpret_cast<I2c*>(static_cast<uint32_t>(inst));
}

} // namespace i2c

#endif /* INC_I2C_H_ */
