#ifndef BRIGHT_FONT_H
#define BRIGHT_FONT_H

/* 8x16 bitmap font for printable ASCII (ADR 0013). Glyph data: kernel/font8x16.c. */

#include <stdint.h>

#define FONT_GLYPHS      95   /* ASCII 32..126 */
#define FONT_GLYPH_ROWS  16
#define FONT_WIDTH       8
#define FONT_HEIGHT      16

extern const uint8_t g_font8x16[FONT_GLYPHS][FONT_GLYPH_ROWS];

#endif
