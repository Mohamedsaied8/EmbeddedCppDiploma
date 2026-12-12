/*
 * ssd1306.cpp
 */

#include "ssd1306.h"
#include "font5x7.h"
#include <cstring>

namespace ssd1306 {

i2c::Status Ssd1306::init() {
    i2c::I2c* bus = i2c::get(m_bus);
    i2c::Status st = bus->isDeviceReady(m_address);
    if (st != i2c::Status::Ok) { return st; }

    // Same sequence as the OLED example project (page addressing mode)
    static const uint8_t kInit[] = {
        cmd::DisplayOff,
        0x20, 0x10,             // memory addressing: page mode
        cmd::SetPageStart,
        0xC8,                   // COM scan direction remapped
        cmd::SetLowColumn, cmd::SetHighColumn,
        0x40,                   // start line 0
        cmd::SetContrast, 0xFF,
        0xA1,                   // segment re-map
        cmd::NormalDisplay,
        0xA8, 0x3F,             // multiplex 1/64
        0xA4,                   // output follows RAM
        0xD3, 0x00,             // display offset 0
        0xD5, 0xF0,             // clock divide / oscillator
        0xD9, 0x22,             // pre-charge
        0xDA, 0x12,             // COM pins
        0xDB, 0x20,             // VCOMH 0.77 Vcc
        0x8D, 0x14,             // charge pump on
        cmd::DisplayOn,
        cmd::DeactivateScroll,
    };
    st = bus->writeReg(m_address, cmd::kControlCommand, kInit, sizeof(kInit));
    if (st != i2c::Status::Ok) { return st; }

    clear();
    return flush();
}

// ---------------------------------------------------------------------------
//  Drawing
// ---------------------------------------------------------------------------
void Ssd1306::clear(Color c) {
    std::memset(m_buffer, (c == Color::White) ? 0xFF : 0x00, sizeof(m_buffer));
}

void Ssd1306::drawPixel(int16_t x, int16_t y, Color c) {
    if ((x < 0) || (y < 0) || (x >= kWidth) || (y >= kHeight)) { return; }
    uint8_t& b = m_buffer[x + (y / 8) * kWidth];
    const uint8_t mask = static_cast<uint8_t>(1U << (y & 7));
    if (c == Color::White) { b |= mask; } else { b &= static_cast<uint8_t>(~mask); }
}

void Ssd1306::drawHLine(int16_t x, int16_t y, int16_t w, Color c) {
    for (int16_t i = 0; i < w; ++i) { drawPixel(static_cast<int16_t>(x + i), y, c); }
}

void Ssd1306::drawVLine(int16_t x, int16_t y, int16_t h, Color c) {
    for (int16_t i = 0; i < h; ++i) { drawPixel(x, static_cast<int16_t>(y + i), c); }
}

void Ssd1306::drawRect(int16_t x, int16_t y, int16_t w, int16_t h, Color c) {
    drawHLine(x, y, w, c);
    drawHLine(x, static_cast<int16_t>(y + h - 1), w, c);
    drawVLine(x, y, h, c);
    drawVLine(static_cast<int16_t>(x + w - 1), y, h, c);
}

void Ssd1306::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, Color c) {
    for (int16_t j = 0; j < h; ++j) { drawHLine(x, static_cast<int16_t>(y + j), w, c); }
}

int16_t Ssd1306::drawChar(int16_t x, int16_t y, char ch, uint8_t scale, Color c) {
    const uint8_t* g = font5x7::glyph(ch);
    for (uint8_t col = 0; col < font5x7::kWidth; ++col) {
        uint8_t bits = g[col];
        for (uint8_t row = 0; row < font5x7::kHeight; ++row, bits >>= 1) {
            if (bits & 1U) {
                if (scale == 1U) {
                    drawPixel(static_cast<int16_t>(x + col), static_cast<int16_t>(y + row), c);
                } else {
                    fillRect(static_cast<int16_t>(x + col * scale),
                             static_cast<int16_t>(y + row * scale), scale, scale, c);
                }
            }
        }
    }
    return static_cast<int16_t>(x + 6 * scale);
}

int16_t Ssd1306::drawString(int16_t x, int16_t y, const char* s, uint8_t scale, Color c) {
    while (*s != '\0') { x = drawChar(x, y, *s++, scale, c); }
    return x;
}

void Ssd1306::drawBar(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t percent) {
    if (percent > 100U) { percent = 100U; }
    drawRect(x, y, w, h);
    const int16_t fill = static_cast<int16_t>(((w - 4) * percent) / 100);
    fillRect(static_cast<int16_t>(x + 2), static_cast<int16_t>(y + 2), fill,
             static_cast<int16_t>(h - 4));
}

// ---------------------------------------------------------------------------
//  Transfer
// ---------------------------------------------------------------------------
i2c::Status Ssd1306::flushPage(uint8_t page) {
    const uint8_t addr[] = {
        static_cast<uint8_t>(cmd::SetPageStart + page),
        cmd::SetLowColumn,
        cmd::SetHighColumn,
    };
    i2c::I2c* bus = i2c::get(m_bus);
    i2c::Status st = bus->writeReg(m_address, cmd::kControlCommand, addr, sizeof(addr));
    if (st == i2c::Status::Ok) {
        st = bus->writeReg(m_address, cmd::kControlData, &m_buffer[page * kWidth], kWidth);
    }
    return st;
}

i2c::Status Ssd1306::flush() {
    for (uint8_t p = 0; p < kPages; ++p) {
        const i2c::Status st = flushPage(p);
        if (st != i2c::Status::Ok) { return st; }
    }
    return i2c::Status::Ok;
}

i2c::Status Ssd1306::setInverted(bool on) {
    return command(on ? cmd::InvertDisplay : cmd::NormalDisplay);
}

} // namespace ssd1306
