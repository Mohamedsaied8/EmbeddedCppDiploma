/*
 * text.h
 *
 *  Tiny fixed-size string builder (no printf / no heap / no float printf).
 */

#ifndef INC_TEXT_H_
#define INC_TEXT_H_

#include <cstdint>
#include <cstddef>

namespace text {

template <size_t N>
class Buffer {
public:
    Buffer() { m_buf[0] = '\0'; }

    const char* c_str() const { return m_buf; }
    size_t size() const       { return m_len; }
    void clear()              { m_len = 0U; m_buf[0] = '\0'; }

    Buffer& add(char c) {
        if (m_len + 1U < N) { m_buf[m_len++] = c; m_buf[m_len] = '\0'; }
        return *this;
    }

    Buffer& add(const char* s) {
        while (*s != '\0') { add(*s++); }
        return *this;
    }

    /// Integer, right-aligned in 'width' characters
    Buffer& add(int32_t v, uint8_t width = 0U) {
        char tmp[12];
        uint8_t n = 0U;
        const bool neg = v < 0;
        uint32_t u = neg ? static_cast<uint32_t>(-(v + 1)) + 1U : static_cast<uint32_t>(v);
        do { tmp[n++] = static_cast<char>('0' + (u % 10U)); u /= 10U; } while (u != 0U);
        if (neg) { tmp[n++] = '-'; }
        for (uint8_t i = n; i < width; ++i) { add(' '); }
        while (n > 0U) { add(tmp[--n]); }
        return *this;
    }

    /// Fixed-point with 'decimals' digits (0..3)
    Buffer& addFixed(float v, uint8_t decimals = 1U, uint8_t width = 0U) {
        int32_t scale = 1;
        for (uint8_t i = 0; i < decimals; ++i) { scale *= 10; }
        const bool neg = v < 0.0f;
        const int32_t scaled = static_cast<int32_t>((neg ? -v : v) * scale + 0.5f);
        const int32_t ip = scaled / scale;
        const int32_t fp = scaled % scale;

        // pre-compute length for right alignment
        uint8_t len = static_cast<uint8_t>((neg ? 1U : 0U) + digits(ip) + (decimals ? decimals + 1U : 0U));
        for (uint8_t i = len; i < width; ++i) { add(' '); }
        if (neg) { add('-'); }
        add(ip);
        if (decimals) {
            add('.');
            for (int32_t d = scale / 10; d > 0; d /= 10) { add(static_cast<char>('0' + (fp / d) % 10)); }
        }
        return *this;
    }

    /// Seconds -> "12m", "3h05", "45s"
    Buffer& addDuration(int32_t s) {
        if (s < 0)          { return add("--"); }
        if (s < 120)        { return add(s).add('s'); }
        if (s < 3600)       { return add(s / 60).add('m'); }
        add(s / 3600).add('h');
        const int32_t m = (s % 3600) / 60;
        if (m < 10) { add('0'); }
        return add(m);
    }

private:
    static uint8_t digits(int32_t v) {
        uint8_t n = 1U;
        while (v >= 10) { v /= 10; ++n; }
        return n;
    }

    char   m_buf[N];
    size_t m_len = 0U;
};

} // namespace text

#endif /* INC_TEXT_H_ */
