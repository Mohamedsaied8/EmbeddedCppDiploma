/*
 * ssd1306.h
 *
 *  SSD1306 128x64 monochrome OLED driver over I2C (C++ rewrite of the
 *  interfacing/STM32CubeProjects/OLED example, same init sequence).
 *
 *  - 1 KB frame buffer in RAM, drawing functions only touch the buffer
 *  - flushPage(p) sends one 128-byte page (8 pixel rows) so a task can
 *    release the shared I2C mutex between pages and keep the bus latency
 *    for the MPU6050 task low (~3.5 ms instead of ~28 ms for a full frame)
 */

#ifndef INC_SSD1306_H_
#define INC_SSD1306_H_

#include "i2c.h"
#include <cstdint>

namespace ssd1306 {

// ============================================================================
//  Constants
// ============================================================================
constexpr uint8_t  kDefaultAddress = 0x3CU;   // 0x78 >> 1 (as in the OLED example)
constexpr uint8_t  kWidth   = 128U;
constexpr uint8_t  kHeight  = 64U;
constexpr uint8_t  kPages   = kHeight / 8U;
constexpr uint16_t kBufferSize = kWidth * kPages;

namespace cmd {
constexpr uint8_t kControlCommand = 0x00U;    // Co = 0, D/C# = 0
constexpr uint8_t kControlData    = 0x40U;    // Co = 0, D/C# = 1
constexpr uint8_t DisplayOff      = 0xAEU;
constexpr uint8_t DisplayOn       = 0xAFU;
constexpr uint8_t SetPageStart    = 0xB0U;    // + page (0..7)
constexpr uint8_t SetLowColumn    = 0x00U;    // + low nibble
constexpr uint8_t SetHighColumn   = 0x10U;    // + high nibble
constexpr uint8_t SetContrast     = 0x81U;
constexpr uint8_t NormalDisplay   = 0xA6U;
constexpr uint8_t InvertDisplay   = 0xA7U;
constexpr uint8_t DeactivateScroll = 0x2EU;
} // namespace cmd

enum class Color : uint8_t {
    Black = 0U,
    White = 1U
};


// ============================================================================
//  Driver class
// ============================================================================
class Ssd1306 {
public:
    constexpr explicit Ssd1306(i2c::Instance bus, uint8_t address = kDefaultAddress)
        : m_bus(bus), m_address(address), m_buffer{} {}

    /// Send the init sequence. Bus must already be constructed.
    i2c::Status init();

    // ---- drawing (frame buffer only) --------------------------------------
    void clear(Color c = Color::Black);
    void drawPixel(int16_t x, int16_t y, Color c = Color::White);
    void drawHLine(int16_t x, int16_t y, int16_t w, Color c = Color::White);
    void drawVLine(int16_t x, int16_t y, int16_t h, Color c = Color::White);
    void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, Color c = Color::White);
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, Color c = Color::White);

    /// 5x7 font, 6 px advance. scale = 1, 2 or 3. Returns x after the text.
    int16_t drawChar(int16_t x, int16_t y, char ch, uint8_t scale = 1U, Color c = Color::White);
    int16_t drawString(int16_t x, int16_t y, const char* s, uint8_t scale = 1U, Color c = Color::White);

    /// Horizontal progress bar, 'percent' 0..100
    void drawBar(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t percent);

    // ---- transfer ----------------------------------------------------------
    i2c::Status flushPage(uint8_t page);
    i2c::Status flush();
    i2c::Status setInverted(bool on);

    static constexpr int16_t textWidth(const char* s, uint8_t scale = 1U) {
        int16_t n = 0;
        while (s[n] != '\0') { ++n; }
        return static_cast<int16_t>(n * 6 * scale);
    }

private:
    i2c::Status command(uint8_t c) {
        return i2c::get(m_bus)->writeReg(m_address, cmd::kControlCommand, &c, 1U);
    }

    i2c::Instance m_bus;
    uint8_t       m_address;
    uint8_t       m_buffer[kBufferSize];
};

} // namespace ssd1306

#endif /* INC_SSD1306_H_ */
