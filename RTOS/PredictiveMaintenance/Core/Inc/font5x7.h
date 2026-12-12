/*
 * font5x7.h
 *
 *  Classic 5x7 ASCII font (0x20..0x7E). Each glyph = 5 column bytes,
 *  bit 0 = top pixel. Stored in flash (constexpr).
 */

#ifndef INC_FONT5X7_H_
#define INC_FONT5X7_H_

#include <cstdint>

namespace font5x7 {

constexpr char    kFirst  = ' ';
constexpr char    kLast   = '~';
constexpr uint8_t kWidth  = 5U;
constexpr uint8_t kHeight = 7U;

extern const uint8_t kGlyphs[(kLast - kFirst + 1) * kWidth];

inline const uint8_t* glyph(char c) {
    if ((c < kFirst) || (c > kLast)) { c = '?'; }
    return &kGlyphs[(c - kFirst) * kWidth];
}

} // namespace font5x7

#endif /* INC_FONT5X7_H_ */
