/*
 * timer.h
 *
 *  STM32F103 general-purpose timer driver (TIM2 / TIM3 / TIM4):
 *    - free-running microsecond time base (used by the DHT11 driver)
 *    - PWM output on channels 1..4 (used by the L293D motor driver)
 *
 *  Same style as uart.h: enum class + constexpr + namespace + memory-mapped
 *  class created with placement operator new.
 */

#ifndef INC_TIMER_H_
#define INC_TIMER_H_

#include "main.h"
#include <cstdint>
#include <cstddef>

namespace tim {

// ============================================================================
//  Constexpr register-bit definitions
// ============================================================================
namespace reg {

// ---- CR1 -------------------------------------------------------------------
constexpr uint32_t CR1_CEN_Pos  = 0U;   // Counter enable
constexpr uint32_t CR1_URS_Pos  = 2U;   // Update request source
constexpr uint32_t CR1_ARPE_Pos = 7U;   // Auto-reload preload enable
constexpr uint32_t CR1_CEN  = (1U << CR1_CEN_Pos);
constexpr uint32_t CR1_URS  = (1U << CR1_URS_Pos);
constexpr uint32_t CR1_ARPE = (1U << CR1_ARPE_Pos);

// ---- EGR -------------------------------------------------------------------
constexpr uint32_t EGR_UG = (1U << 0);  // Update generation

// ---- SR --------------------------------------------------------------------
constexpr uint32_t SR_UIF = (1U << 0);

// ---- CCMRx : one byte per channel ----------------------------------------
constexpr uint32_t CCMR_OCxPE_Pos = 3U;  // Output compare preload enable
constexpr uint32_t CCMR_OCxM_Pos  = 4U;  // Output compare mode [6:4]
constexpr uint32_t CCMR_OCxM_Msk  = (0x7U << CCMR_OCxM_Pos);
constexpr uint32_t CCMR_CCxS_Msk  = 0x3U;  // 00 = output
constexpr uint32_t CCMR_ChannelMsk = 0xFFU;

// ---- CCER : 4 bits per channel -------------------------------------------
constexpr uint32_t CCER_CCxE = (1U << 0);   // capture/compare output enable
constexpr uint32_t CCER_CCxP = (1U << 1);   // output polarity (1 = active low)

// ---- RCC APB1 clock enable bits -------------------------------------------
constexpr uint32_t kRccTim2En = (1U << 0);
constexpr uint32_t kRccTim3En = (1U << 1);
constexpr uint32_t kRccTim4En = (1U << 2);

} // namespace reg


// ============================================================================
//  Compile-time constants
// ============================================================================
constexpr uint32_t kTimerClock = 8'000'000U;   // APB1 = HSI 8 MHz, prescaler 1


// ============================================================================
//  Enum classes
// ============================================================================

/// Timer instance (value = base address)
enum class Instance : uint32_t {
    Tim2 = 0x40000000U,
    Tim3 = 0x40000400U,
    Tim4 = 0x40000800U
};

/// Capture / compare channel
enum class Channel : uint8_t {
    Ch1 = 0U,
    Ch2 = 1U,
    Ch3 = 2U,
    Ch4 = 3U
};

/// Output compare mode - CCMRx OCxM[2:0]
enum class OutputMode : uint32_t {
    Frozen        = 0x0U,
    ForceInactive = 0x4U,
    ForceActive   = 0x5U,
    Pwm1          = 0x6U,   // active while CNT < CCR
    Pwm2          = 0x7U
};

/// Output polarity - CCER CCxP
enum class Polarity : uint32_t {
    ActiveHigh = 0U,
    ActiveLow  = 1U
};


// ============================================================================
//  Compile-time helpers
// ============================================================================

/// Prescaler register value for a wanted counter tick frequency
constexpr uint16_t computePrescaler(uint32_t tickHz, uint32_t timerClock = kTimerClock) {
    return static_cast<uint16_t>((timerClock / tickHz) - 1U);
}

static_assert(computePrescaler(1'000'000U) == 7U, "1 MHz tick from 8 MHz needs PSC = 7");


// ============================================================================
//  Timer class - memory-mapped at the hardware base address
// ============================================================================
class Timer {
public:
    /// Constructor - enables the RCC clock and stops the counter
    explicit Timer(Instance inst) {
        enableRccClock(inst);
        m_CR1 &= ~reg::CR1_CEN;
    }

    void* operator new(size_t, Instance inst) {
        return reinterpret_cast<void*>(static_cast<uint32_t>(inst));
    }
    void operator delete(void*) {}

    // -----------------------------------------------------------------------
    //  Time base
    // -----------------------------------------------------------------------

    /// Configure tick frequency + period and start counting
    void startTimeBase(uint32_t tickHz, uint16_t autoReload) {
        m_PSC = computePrescaler(tickHz);
        m_ARR = autoReload;
        m_CR1 |= reg::CR1_ARPE | reg::CR1_URS;
        m_EGR = reg::EGR_UG;          // load PSC/ARR shadow registers now
        m_SR  = ~reg::SR_UIF;         // clear the UIF the UG just set
        m_CNT = 0U;
        m_CR1 |= reg::CR1_CEN;
    }

    /// 1 MHz free-running 16-bit counter -> elapsed() / delayUs()
    void startMicrosecondCounter() { startTimeBase(1'000'000U, 0xFFFFU); }

    uint16_t counter() const { return static_cast<uint16_t>(m_CNT); }

    /// Ticks since 'start' (wrap-around safe for 16-bit counters)
    uint16_t elapsedSince(uint16_t start) const {
        return static_cast<uint16_t>(counter() - start);
    }

    /// Busy-wait (only for short protocol timings, < 65 ms)
    void delayUs(uint16_t us) const {
        const uint16_t start = counter();
        while (elapsedSince(start) < us) {}
    }

    void stop()  { m_CR1 &= ~reg::CR1_CEN; }
    void start() { m_CR1 |=  reg::CR1_CEN; }

    // -----------------------------------------------------------------------
    //  PWM
    // -----------------------------------------------------------------------

    /// Configure 'ch' as PWM output. Call startTimeBase() for the frequency.
    void configurePwm(Channel ch, OutputMode mode = OutputMode::Pwm1,
                      Polarity pol = Polarity::ActiveHigh) {
        const uint32_t idx   = static_cast<uint32_t>(ch);
        volatile uint32_t& ccmr = (idx < 2U) ? m_CCMR1 : m_CCMR2;
        const uint32_t shift = (idx % 2U) * 8U;

        uint32_t cfg = (static_cast<uint32_t>(mode) << reg::CCMR_OCxM_Pos)
                     | (1U << reg::CCMR_OCxPE_Pos);           // CCxS = 00 output
        ccmr = (ccmr & ~(reg::CCMR_ChannelMsk << shift)) | (cfg << shift);

        const uint32_t ccerShift = idx * 4U;
        m_CCER = (m_CCER & ~((reg::CCER_CCxE | reg::CCER_CCxP) << ccerShift))
               | ((reg::CCER_CCxE | (static_cast<uint32_t>(pol) * reg::CCER_CCxP)) << ccerShift);
        setCompare(ch, 0U);
    }

    void setCompare(Channel ch, uint16_t value) {
        switch (ch) {
            case Channel::Ch1: m_CCR1 = value; break;
            case Channel::Ch2: m_CCR2 = value; break;
            case Channel::Ch3: m_CCR3 = value; break;
            case Channel::Ch4: m_CCR4 = value; break;
        }
    }

    /// Duty cycle in per-mille (0..1000) of the current period
    void setDutyPermille(Channel ch, uint16_t permille) {
        if (permille > 1000U) { permille = 1000U; }
        const uint32_t period = m_ARR + 1U;
        setCompare(ch, static_cast<uint16_t>((period * permille) / 1000U));
    }

    uint16_t autoReload() const { return static_cast<uint16_t>(m_ARR); }

private:
    // -----------------------------------------------------------------------
    //  Hardware registers - layout must match TIM_TypeDef
    // -----------------------------------------------------------------------
    volatile uint32_t m_CR1;    // 0x00
    volatile uint32_t m_CR2;    // 0x04
    volatile uint32_t m_SMCR;   // 0x08
    volatile uint32_t m_DIER;   // 0x0C
    volatile uint32_t m_SR;     // 0x10
    volatile uint32_t m_EGR;    // 0x14
    volatile uint32_t m_CCMR1;  // 0x18
    volatile uint32_t m_CCMR2;  // 0x1C
    volatile uint32_t m_CCER;   // 0x20
    volatile uint32_t m_CNT;    // 0x24
    volatile uint32_t m_PSC;    // 0x28
    volatile uint32_t m_ARR;    // 0x2C
    volatile uint32_t m_RCR;    // 0x30
    volatile uint32_t m_CCR1;   // 0x34
    volatile uint32_t m_CCR2;   // 0x38
    volatile uint32_t m_CCR3;   // 0x3C
    volatile uint32_t m_CCR4;   // 0x40
    volatile uint32_t m_BDTR;   // 0x44
    volatile uint32_t m_DCR;    // 0x48
    volatile uint32_t m_DMAR;   // 0x4C

    static void enableRccClock(Instance inst) {
        switch (inst) {
            case Instance::Tim2: RCC->APB1ENR |= reg::kRccTim2En; break;
            case Instance::Tim3: RCC->APB1ENR |= reg::kRccTim3En; break;
            case Instance::Tim4: RCC->APB1ENR |= reg::kRccTim4En; break;
        }
        (void)RCC->APB1ENR;
    }
};

/// Get an already-constructed timer without touching its registers
inline Timer* get(Instance inst) {
    return reinterpret_cast<Timer*>(static_cast<uint32_t>(inst));
}

} // namespace tim

#endif /* INC_TIMER_H_ */
