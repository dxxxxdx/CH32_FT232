#ifndef CH32_FT232_ASCII_FONT_H
#define CH32_FT232_ASCII_FONT_H

#include <stdint.h>

/* 返回 7 行、每行低 5 位有效的原 ASCII 字库；未知字符返回问号。 */
const uint8_t *AsciiFont_GetGlyph(uint8_t c);

#endif /* CH32_FT232_ASCII_FONT_H */
