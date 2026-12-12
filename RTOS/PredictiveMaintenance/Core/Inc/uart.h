/*
 * uart.h
 *
 *  Created on: Sep 5, 2023
 *      Author: MMohamedSaid
 *
 *  Complete STM32F103 USART driver using modern C++ features:
 *    - enum class for type-safe configuration
 *    - constexpr for compile-time bit positions and masks
 *    - namespace for encapsulation
 *    - Memory-mapped class via placement operator new
 */

#ifndef INC_UART_H_
#define INC_UART_H_

#include "main.h"
#include <cstdint>
#include <cstddef>

namespace uart {

// ============================================================================
//  Constexpr register-bit definitions  (positions & masks)
// ============================================================================

namespace reg {

// ---- SR (Status Register) --------------------------------------------------
constexpr uint32_t SR_PE_Pos    = 0U;   // Parity error
constexpr uint32_t SR_FE_Pos    = 1U;   // Framing error
constexpr uint32_t SR_NE_Pos    = 2U;   // Noise error
constexpr uint32_t SR_ORE_Pos   = 3U;   // Overrun error
constexpr uint32_t SR_IDLE_Pos  = 4U;   // IDLE line detected
constexpr uint32_t SR_RXNE_Pos  = 5U;   // Read data register not empty
constexpr uint32_t SR_TC_Pos    = 6U;   // Transmission complete
constexpr uint32_t SR_TXE_Pos   = 7U;   // Transmit data register empty
constexpr uint32_t SR_LBD_Pos   = 8U;   // LIN break detection
constexpr uint32_t SR_CTS_Pos   = 9U;   // CTS flag

constexpr uint32_t SR_PE   = (1U << SR_PE_Pos);
constexpr uint32_t SR_FE   = (1U << SR_FE_Pos);
constexpr uint32_t SR_NE   = (1U << SR_NE_Pos);
constexpr uint32_t SR_ORE  = (1U << SR_ORE_Pos);
constexpr uint32_t SR_IDLE = (1U << SR_IDLE_Pos);
constexpr uint32_t SR_RXNE = (1U << SR_RXNE_Pos);
constexpr uint32_t SR_TC   = (1U << SR_TC_Pos);
constexpr uint32_t SR_TXE  = (1U << SR_TXE_Pos);
constexpr uint32_t SR_LBD  = (1U << SR_LBD_Pos);
constexpr uint32_t SR_CTS  = (1U << SR_CTS_Pos);

// ---- CR1 (Control Register 1) ---------------------------------------------
constexpr uint32_t CR1_SBK_Pos   = 0U;   // Send break
constexpr uint32_t CR1_RWU_Pos   = 1U;   // Receiver wake-up
constexpr uint32_t CR1_RE_Pos    = 2U;   // Receiver enable
constexpr uint32_t CR1_TE_Pos    = 3U;   // Transmitter enable
constexpr uint32_t CR1_IDLEIE_Pos= 4U;   // IDLE interrupt enable
constexpr uint32_t CR1_RXNEIE_Pos= 5U;   // RXNE interrupt enable
constexpr uint32_t CR1_TCIE_Pos  = 6U;   // Transmission complete interrupt enable
constexpr uint32_t CR1_TXEIE_Pos = 7U;   // TXE interrupt enable
constexpr uint32_t CR1_PEIE_Pos  = 8U;   // PE interrupt enable
constexpr uint32_t CR1_PS_Pos    = 9U;   // Parity selection
constexpr uint32_t CR1_PCE_Pos   = 10U;  // Parity control enable
constexpr uint32_t CR1_WAKE_Pos  = 11U;  // Wake-up method
constexpr uint32_t CR1_M_Pos     = 12U;  // Word length
constexpr uint32_t CR1_UE_Pos    = 13U;  // USART enable

constexpr uint32_t CR1_SBK    = (1U << CR1_SBK_Pos);
constexpr uint32_t CR1_RWU    = (1U << CR1_RWU_Pos);
constexpr uint32_t CR1_RE     = (1U << CR1_RE_Pos);
constexpr uint32_t CR1_TE     = (1U << CR1_TE_Pos);
constexpr uint32_t CR1_IDLEIE = (1U << CR1_IDLEIE_Pos);
constexpr uint32_t CR1_RXNEIE = (1U << CR1_RXNEIE_Pos);
constexpr uint32_t CR1_TCIE   = (1U << CR1_TCIE_Pos);
constexpr uint32_t CR1_TXEIE  = (1U << CR1_TXEIE_Pos);
constexpr uint32_t CR1_PEIE   = (1U << CR1_PEIE_Pos);
constexpr uint32_t CR1_PS     = (1U << CR1_PS_Pos);
constexpr uint32_t CR1_PCE    = (1U << CR1_PCE_Pos);
constexpr uint32_t CR1_WAKE   = (1U << CR1_WAKE_Pos);
constexpr uint32_t CR1_M      = (1U << CR1_M_Pos);
constexpr uint32_t CR1_UE     = (1U << CR1_UE_Pos);

// ---- CR2 (Control Register 2) ---------------------------------------------
constexpr uint32_t CR2_ADD_Pos   = 0U;   // Address of the USART node [3:0]
constexpr uint32_t CR2_LBDL_Pos  = 5U;   // LIN break detection length
constexpr uint32_t CR2_LBDIE_Pos = 6U;   // LIN break detection interrupt enable
constexpr uint32_t CR2_LBCL_Pos  = 8U;   // Last bit clock pulse
constexpr uint32_t CR2_CPHA_Pos  = 9U;   // Clock phase
constexpr uint32_t CR2_CPOL_Pos  = 10U;  // Clock polarity
constexpr uint32_t CR2_CLKEN_Pos = 11U;  // Clock enable
constexpr uint32_t CR2_STOP_Pos  = 12U;  // STOP bits [13:12]
constexpr uint32_t CR2_LINEN_Pos = 14U;  // LIN mode enable

constexpr uint32_t CR2_ADD_Msk  = (0xFU << CR2_ADD_Pos);
constexpr uint32_t CR2_LBDL     = (1U << CR2_LBDL_Pos);
constexpr uint32_t CR2_LBDIE    = (1U << CR2_LBDIE_Pos);
constexpr uint32_t CR2_LBCL     = (1U << CR2_LBCL_Pos);
constexpr uint32_t CR2_CPHA     = (1U << CR2_CPHA_Pos);
constexpr uint32_t CR2_CPOL     = (1U << CR2_CPOL_Pos);
constexpr uint32_t CR2_CLKEN    = (1U << CR2_CLKEN_Pos);
constexpr uint32_t CR2_STOP_Msk = (0x3U << CR2_STOP_Pos);
constexpr uint32_t CR2_LINEN    = (1U << CR2_LINEN_Pos);

// ---- CR3 (Control Register 3) ---------------------------------------------
constexpr uint32_t CR3_EIE_Pos   = 0U;   // Error interrupt enable
constexpr uint32_t CR3_IREN_Pos  = 1U;   // IrDA mode enable
constexpr uint32_t CR3_IRLP_Pos  = 2U;   // IrDA low-power
constexpr uint32_t CR3_HDSEL_Pos = 3U;   // Half-duplex selection
constexpr uint32_t CR3_NACK_Pos  = 4U;   // Smartcard NACK enable
constexpr uint32_t CR3_SCEN_Pos  = 5U;   // Smartcard mode enable
constexpr uint32_t CR3_DMAR_Pos  = 6U;   // DMA enable receiver
constexpr uint32_t CR3_DMAT_Pos  = 7U;   // DMA enable transmitter
constexpr uint32_t CR3_RTSE_Pos  = 8U;   // RTS enable
constexpr uint32_t CR3_CTSE_Pos  = 9U;   // CTS enable
constexpr uint32_t CR3_CTSIE_Pos = 10U;  // CTS interrupt enable

constexpr uint32_t CR3_EIE   = (1U << CR3_EIE_Pos);
constexpr uint32_t CR3_IREN  = (1U << CR3_IREN_Pos);
constexpr uint32_t CR3_IRLP  = (1U << CR3_IRLP_Pos);
constexpr uint32_t CR3_HDSEL = (1U << CR3_HDSEL_Pos);
constexpr uint32_t CR3_NACK  = (1U << CR3_NACK_Pos);
constexpr uint32_t CR3_SCEN  = (1U << CR3_SCEN_Pos);
constexpr uint32_t CR3_DMAR  = (1U << CR3_DMAR_Pos);
constexpr uint32_t CR3_DMAT  = (1U << CR3_DMAT_Pos);
constexpr uint32_t CR3_RTSE  = (1U << CR3_RTSE_Pos);
constexpr uint32_t CR3_CTSE  = (1U << CR3_CTSE_Pos);
constexpr uint32_t CR3_CTSIE = (1U << CR3_CTSIE_Pos);

// ---- GTPR (Guard Time and Prescaler Register) ------------------------------
constexpr uint32_t GTPR_PSC_Pos = 0U;   // Prescaler value [7:0]
constexpr uint32_t GTPR_GT_Pos  = 8U;   // Guard time value [7:0]
constexpr uint32_t GTPR_PSC_Msk = (0xFFU << GTPR_PSC_Pos);
constexpr uint32_t GTPR_GT_Msk  = (0xFFU << GTPR_GT_Pos);

// ---- RCC APB clock enable bits (use unique names to avoid CMSIS macro clash)
constexpr uint32_t kRccAfioEn   = (1U << 0);   // APB2ENR AFIOEN
constexpr uint32_t kRccIopaEn   = (1U << 2);   // APB2ENR IOPAEN
constexpr uint32_t kRccIopbEn   = (1U << 3);   // APB2ENR IOPBEN
constexpr uint32_t kRccUsart1En = (1U << 14);  // APB2ENR USART1EN
constexpr uint32_t kRccUsart2En = (1U << 17);  // APB1ENR USART2EN
constexpr uint32_t kRccUsart3En = (1U << 18);  // APB1ENR USART3EN

} // namespace reg


// ============================================================================
//  Compile-time system clock constant
// ============================================================================
constexpr uint32_t kSystemClock = 8'000'000U;  // Default HSI = 8 MHz


// ============================================================================
//  Enum classes — type-safe configuration options
// ============================================================================

/// USART peripheral instance (value = base address)
enum class Instance : uint32_t {
    Usart1 = 0x40013800U,
    Usart2 = 0x40004400U,
    Usart3 = 0x40004800U
};

/// Word length — CR1 bit 12 (M)
enum class WordLength : uint32_t {
    Bits8 = 0U,
    Bits9 = (1U << 12)
};

/// Parity — CR1 bits 10 (PCE), 9 (PS)
enum class Parity : uint32_t {
    None = 0U,
    Even = (1U << 10),                 // PCE=1, PS=0
    Odd  = (1U << 10) | (1U << 9)      // PCE=1, PS=1
};

/// Stop bits — CR2 bits [13:12]
enum class StopBits : uint32_t {
    One        = (0b00U << 12),
    Half       = (0b01U << 12),
    Two        = (0b10U << 12),
    OneAndHalf = (0b11U << 12)
};

/// Transmit / Receive mode — CR1 bits 3 (TE), 2 (RE)
enum class Mode : uint32_t {
    Rx   = (1U << 2),
    Tx   = (1U << 3),
    RxTx = (1U << 2) | (1U << 3)
};

/// Hardware flow control — CR3 bits 9 (CTSE), 8 (RTSE)
enum class HwFlowControl : uint32_t {
    None   = 0U,
    RTS    = (1U << 8),
    CTS    = (1U << 9),
    RtsCts = (1U << 8) | (1U << 9)
};

/// Synchronous clock polarity — CR2 bit 10 (CPOL)
enum class ClockPolarity : uint32_t {
    Low  = 0U,
    High = (1U << 10)
};

/// Synchronous clock phase — CR2 bit 9 (CPHA)
enum class ClockPhase : uint32_t {
    FirstEdge  = 0U,
    SecondEdge = (1U << 9)
};

/// Last bit clock pulse — CR2 bit 8 (LBCL)
enum class LastBitClockPulse : uint32_t {
    Disable = 0U,
    Enable  = (1U << 8)
};

/// Wake-up method — CR1 bit 11 (WAKE)
enum class WakeupMethod : uint32_t {
    IdleLine    = 0U,
    AddressMark = (1U << 11)
};

/// LIN break detection length — CR2 bit 5 (LBDL)
enum class LinBreakLength : uint32_t {
    Bit10 = 0U,
    Bit11 = (1U << 5)
};

/// IrDA mode power — CR3 bit 2 (IRLP)
enum class IrdaPower : uint32_t {
    Normal   = 0U,
    LowPower = (1U << 2)
};

/// Status register flags — for polling / checking
enum class StatusFlag : uint32_t {
    PE   = (1U << 0),    // Parity error
    FE   = (1U << 1),    // Framing error
    NE   = (1U << 2),    // Noise error
    ORE  = (1U << 3),    // Overrun error
    IDLE = (1U << 4),    // IDLE line detected
    RXNE = (1U << 5),    // Read data register not empty
    TC   = (1U << 6),    // Transmission complete
    TXE  = (1U << 7),    // Transmit data register empty
    LBD  = (1U << 8),    // LIN break detection
    CTS  = (1U << 9)     // CTS flag
};

/// Interrupt sources
enum class Interrupt : uint32_t {
    // CR1 interrupts
    IDLE  = (1U << 4),   // IDLEIE
    RXNE  = (1U << 5),   // RXNEIE
    TC    = (1U << 6),   // TCIE
    TXE   = (1U << 7),   // TXEIE
    PE    = (1U << 8),   // PEIE
    // Sentinel to mark CR2/CR3 interrupts (offset by 16/24 for dispatch)
};

/// DMA request direction
enum class DmaDirection : uint32_t {
    Rx = (1U << 6),      // DMAR
    Tx = (1U << 7)       // DMAT
};

/// Common baud rate values (raw integral values, used with setBaudRate)
enum class BaudRate : uint32_t {
    B1200   =   1200U,
    B2400   =   2400U,
    B4800   =   4800U,
    B9600   =   9600U,
    B19200  =  19200U,
    B38400  =  38400U,
    B57600  =  57600U,
    B115200 = 115200U
};


// ============================================================================
//  Compile-time helpers
// ============================================================================

/// Compute BRR register value at compile time (16x oversampling)
constexpr uint32_t computeBRR(uint32_t pclk, uint32_t baud) {
    // USARTDIV = pclk / (16 * baud)
    // BRR mantissa = integer part, BRR fraction = fractional * 16
    uint32_t integerdiv  = (25U * pclk) / (4U * baud);     // 25 * USARTDIV
    uint32_t mantissa    = integerdiv / 100U;
    uint32_t fraction    = ((integerdiv - (mantissa * 100U)) * 16U + 50U) / 100U;
    return (mantissa << 4) | (fraction & 0x0FU);
}

/// Get the APB peripheral clock for a given instance
/// (USART1 is on APB2 at a higher speed; USART2/3 are on APB1)
constexpr uint32_t getPeripheralClock(Instance inst) {
    // Simplified: assumes no prescaler (APB1 = APB2 = system clock)
    // Adjust if using PLL or different APB dividers
    (void)inst;
    return kSystemClock;
}


// ============================================================================
//  Usart class — memory-mapped at the hardware base address
// ============================================================================

class Usart {
public:
    // -----------------------------------------------------------------------
    //  Construction & placement new
    // -----------------------------------------------------------------------

    /// Constructor — enables RCC clock, configures GPIO, sets default 8N1 @ 9600
    Usart(Instance inst) {
        enableRccClock(inst);
        configureGpio(inst);

        // Default configuration: 8N1, 9600 baud, Rx+Tx
        const uint32_t pclk = getPeripheralClock(inst);
        m_BRR = computeBRR(pclk, static_cast<uint32_t>(BaudRate::B9600));
        m_CR1 = static_cast<uint32_t>(Mode::RxTx);
        m_CR1 |= reg::CR1_UE;  // Enable USART
    }

    /// Placement new: maps the object at the peripheral base address
    void* operator new(size_t, Instance inst) {
        return reinterpret_cast<void*>(static_cast<uint32_t>(inst));
    }

    // Prevent accidental delete
    void operator delete(void*) {}

    // -----------------------------------------------------------------------
    //  Configuration setters  (call BEFORE enabling UE, or disable UE first)
    // -----------------------------------------------------------------------

    void setWordLength(WordLength wl) {
        m_CR1 = (m_CR1 & ~reg::CR1_M) | static_cast<uint32_t>(wl);
    }

    void setParity(Parity p) {
        m_CR1 = (m_CR1 & ~(reg::CR1_PCE | reg::CR1_PS)) | static_cast<uint32_t>(p);
    }

    void setStopBits(StopBits sb) {
        m_CR2 = (m_CR2 & ~reg::CR2_STOP_Msk) | static_cast<uint32_t>(sb);
    }

    void setMode(Mode m) {
        m_CR1 = (m_CR1 & ~(reg::CR1_RE | reg::CR1_TE)) | static_cast<uint32_t>(m);
    }

    void setBaudRate(BaudRate baud, uint32_t pclk = kSystemClock) {
        m_BRR = computeBRR(pclk, static_cast<uint32_t>(baud));
    }

    void setBaudRateRaw(uint32_t baud, uint32_t pclk = kSystemClock) {
        m_BRR = computeBRR(pclk, baud);
    }

    void setHwFlowControl(HwFlowControl fc) {
        m_CR3 = (m_CR3 & ~(reg::CR3_RTSE | reg::CR3_CTSE)) | static_cast<uint32_t>(fc);
    }

    void setWakeupMethod(WakeupMethod wk) {
        m_CR1 = (m_CR1 & ~reg::CR1_WAKE) | static_cast<uint32_t>(wk);
    }

    /// Set USART node address for multi-processor communication (4-bit)
    void setNodeAddress(uint8_t addr) {
        m_CR2 = (m_CR2 & ~reg::CR2_ADD_Msk) | (addr & 0x0FU);
    }

    // -----------------------------------------------------------------------
    //  Synchronous mode (clock output on CK pin)
    // -----------------------------------------------------------------------

    void enableSynchronousMode(ClockPolarity cpol, ClockPhase cpha,
                                LastBitClockPulse lbcl) {
        m_CR2 = (m_CR2 & ~(reg::CR2_CPOL | reg::CR2_CPHA | reg::CR2_LBCL | reg::CR2_CLKEN))
                | static_cast<uint32_t>(cpol)
                | static_cast<uint32_t>(cpha)
                | static_cast<uint32_t>(lbcl)
                | reg::CR2_CLKEN;
    }

    void disableSynchronousMode() {
        m_CR2 &= ~(reg::CR2_CLKEN | reg::CR2_CPOL | reg::CR2_CPHA | reg::CR2_LBCL);
    }

    // -----------------------------------------------------------------------
    //  LIN mode
    // -----------------------------------------------------------------------

    void enableLin(LinBreakLength len) {
        m_CR2 = (m_CR2 & ~(reg::CR2_LBDL | reg::CR2_LINEN))
                | static_cast<uint32_t>(len)
                | reg::CR2_LINEN;
    }

    void disableLin() {
        m_CR2 &= ~reg::CR2_LINEN;
    }

    void enableLinBreakInterrupt()  { m_CR2 |=  reg::CR2_LBDIE; }
    void disableLinBreakInterrupt() { m_CR2 &= ~reg::CR2_LBDIE; }

    // -----------------------------------------------------------------------
    //  IrDA mode
    // -----------------------------------------------------------------------

    void enableIrda(IrdaPower power = IrdaPower::Normal) {
        m_CR3 = (m_CR3 & ~(reg::CR3_IRLP | reg::CR3_IREN))
                | static_cast<uint32_t>(power)
                | reg::CR3_IREN;
    }

    void disableIrda() {
        m_CR3 &= ~(reg::CR3_IREN | reg::CR3_IRLP);
    }

    // -----------------------------------------------------------------------
    //  Smartcard mode
    // -----------------------------------------------------------------------

    void enableSmartcard(bool enableNack = true) {
        m_CR3 |= reg::CR3_SCEN;
        if (enableNack) m_CR3 |= reg::CR3_NACK;
    }

    void disableSmartcard() {
        m_CR3 &= ~(reg::CR3_SCEN | reg::CR3_NACK);
    }

    /// Set guard time (GTPR[15:8]) and prescaler (GTPR[7:0])
    void setGuardTimeAndPrescaler(uint8_t guardTime, uint8_t prescaler) {
        m_GTPR = (static_cast<uint32_t>(guardTime) << reg::GTPR_GT_Pos)
               | (static_cast<uint32_t>(prescaler) << reg::GTPR_PSC_Pos);
    }

    // -----------------------------------------------------------------------
    //  Half-duplex (single wire) mode
    // -----------------------------------------------------------------------

    void enableHalfDuplex()  { m_CR3 |=  reg::CR3_HDSEL; }
    void disableHalfDuplex() { m_CR3 &= ~reg::CR3_HDSEL; }

    // -----------------------------------------------------------------------
    //  DMA control
    // -----------------------------------------------------------------------

    void enableDma(DmaDirection dir)  { m_CR3 |=  static_cast<uint32_t>(dir); }
    void disableDma(DmaDirection dir) { m_CR3 &= ~static_cast<uint32_t>(dir); }

    // -----------------------------------------------------------------------
    //  Interrupts
    // -----------------------------------------------------------------------

    /// Enable a CR1-mapped interrupt (IDLE, RXNE, TC, TXE, PE)
    void enableInterrupt(Interrupt it)  { m_CR1 |=  static_cast<uint32_t>(it); }

    /// Disable a CR1-mapped interrupt
    void disableInterrupt(Interrupt it) { m_CR1 &= ~static_cast<uint32_t>(it); }

    /// Enable CTS interrupt (CR3 bit 10)
    void enableCtsInterrupt()  { m_CR3 |=  reg::CR3_CTSIE; }
    void disableCtsInterrupt() { m_CR3 &= ~reg::CR3_CTSIE; }

    /// Enable error interrupt (CR3 bit 0 — FE, ORE, NE in multi-buffer DMA)
    void enableErrorInterrupt()  { m_CR3 |=  reg::CR3_EIE; }
    void disableErrorInterrupt() { m_CR3 &= ~reg::CR3_EIE; }

    // -----------------------------------------------------------------------
    //  Status register
    // -----------------------------------------------------------------------

    bool getFlag(StatusFlag flag) const {
        return (m_SR & static_cast<uint32_t>(flag)) != 0U;
    }

    void clearFlag(StatusFlag flag) {
        // Most SR flags are cleared by a read of SR then a read/write of DR,
        // but LBD and CTS can be cleared directly by writing 0.
        m_SR &= ~static_cast<uint32_t>(flag);
    }

    // -----------------------------------------------------------------------
    //  USART enable / disable
    // -----------------------------------------------------------------------

    void enable()  { m_CR1 |=  reg::CR1_UE; }
    void disable() { m_CR1 &= ~reg::CR1_UE; }

    /// Enter mute mode (receiver wake-up)
    void enterMuteMode()  { m_CR1 |=  reg::CR1_RWU; }
    void exitMuteMode()   { m_CR1 &= ~reg::CR1_RWU; }

    /// Send a break character
    void sendBreak() { m_CR1 |= reg::CR1_SBK; }

    // -----------------------------------------------------------------------
    //  Data transfer
    // -----------------------------------------------------------------------

    /// Blocking read — waits for RXNE
    char read() {
        while (!getFlag(StatusFlag::RXNE)) {}
        return static_cast<char>(m_DR & 0x00FFU);
    }

    /// Blocking read 9-bit — waits for RXNE
    uint16_t read9() {
        while (!getFlag(StatusFlag::RXNE)) {}
        return static_cast<uint16_t>(m_DR & 0x01FFU);
    }

    /// Blocking send single char — waits for TXE
    void sendChar(char data) {
        m_DR = static_cast<uint32_t>(data) & 0xFFU;
        while (!getFlag(StatusFlag::TXE)) {}
    }

    /// Blocking send 9-bit data — waits for TXE
    void sendData9(uint16_t data) {
        m_DR = data & 0x01FFU;
        while (!getFlag(StatusFlag::TXE)) {}
    }

    /// Blocking send null-terminated string
    void sendString(const char* str) {
        while (*str != '\0') {
            sendChar(*str++);
        }
    }

    /// Wait until transmission is fully complete (TC flag)
    void waitTransmissionComplete() {
        while (!getFlag(StatusFlag::TC)) {}
    }

    // -----------------------------------------------------------------------
    //  Direct register access (for advanced / non-standard use)
    // -----------------------------------------------------------------------

    volatile uint32_t& statusReg()   { return m_SR;   }
    volatile uint32_t& dataReg()     { return m_DR;   }
    volatile uint32_t& baudRateReg() { return m_BRR;  }
    volatile uint32_t& controlReg1() { return m_CR1;  }
    volatile uint32_t& controlReg2() { return m_CR2;  }
    volatile uint32_t& controlReg3() { return m_CR3;  }
    volatile uint32_t& guardTimeReg(){ return m_GTPR; }

private:
    // -----------------------------------------------------------------------
    //  Hardware registers — layout must match USART_TypeDef (7 × 32-bit)
    //    SR   @ offset 0x00
    //    DR   @ offset 0x04
    //    BRR  @ offset 0x08
    //    CR1  @ offset 0x0C
    //    CR2  @ offset 0x10
    //    CR3  @ offset 0x14
    //    GTPR @ offset 0x18
    // -----------------------------------------------------------------------
    volatile uint32_t m_SR;
    volatile uint32_t m_DR;
    volatile uint32_t m_BRR;
    volatile uint32_t m_CR1;
    volatile uint32_t m_CR2;
    volatile uint32_t m_CR3;
    volatile uint32_t m_GTPR;

    // -----------------------------------------------------------------------
    //  RCC clock enable helper
    // -----------------------------------------------------------------------
    static void enableRccClock(Instance inst) {
        switch (inst) {
            case Instance::Usart1:
                RCC->APB2ENR |= reg::kRccAfioEn
                              | reg::kRccIopaEn
                              | reg::kRccUsart1En;
                break;
            case Instance::Usart2:
                RCC->APB2ENR |= reg::kRccAfioEn
                              | reg::kRccIopaEn;
                RCC->APB1ENR |= reg::kRccUsart2En;
                break;
            case Instance::Usart3:
                RCC->APB2ENR |= reg::kRccAfioEn
                              | reg::kRccIopbEn;
                RCC->APB1ENR |= reg::kRccUsart3En;
                break;
        }
    }

    // -----------------------------------------------------------------------
    //  GPIO alternate-function configuration helper
    //    USART1: PA9  (TX, AF push-pull), PA10 (RX, input floating)
    //    USART2: PA2  (TX, AF push-pull), PA3  (RX, input floating)
    //    USART3: PB10 (TX, AF push-pull), PB11 (RX, input floating)
    // -----------------------------------------------------------------------
    static void configureGpio(Instance inst) {
        switch (inst) {
            case Instance::Usart1:
                // PA9 = AF push-pull 50MHz (CNF=10, MODE=11 → 0b1011 = 0x0B)
                GPIOA->CRH = (GPIOA->CRH & ~(0xFU << 4))  | (0x0BU << 4);
                // PA10 = Input floating (CNF=01, MODE=00 → 0b0100 = 0x04)
                GPIOA->CRH = (GPIOA->CRH & ~(0xFU << 8))  | (0x04U << 8);
                break;
            case Instance::Usart2:
                // PA2 = AF push-pull 50MHz
                GPIOA->CRL = (GPIOA->CRL & ~(0xFU << 8))  | (0x0BU << 8);
                // PA3 = Input floating
                GPIOA->CRL = (GPIOA->CRL & ~(0xFU << 12)) | (0x04U << 12);
                break;
            case Instance::Usart3:
                // PB10 = AF push-pull 50MHz
                GPIOB->CRH = (GPIOB->CRH & ~(0xFU << 8))  | (0x0BU << 8);
                // PB11 = Input floating
                GPIOB->CRH = (GPIOB->CRH & ~(0xFU << 12)) | (0x04U << 12);
                break;
        }
    }
};

} // namespace uart

#endif /* INC_UART_H_ */
