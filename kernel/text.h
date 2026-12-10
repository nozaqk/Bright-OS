#ifndef BRIGHT_TEXT_H
#define BRIGHT_TEXT_H

/* Text drawing with the 8x16 font (ADR 0013). Cells are opaque: background fills the cell. */

#include "gfx.h"

/* Draws one character cell at (x, y), clipped to clip. */
void text_draw_char(const struct gfx_surface *s, struct gfx_rect clip, int32_t x, int32_t y,
                    char c, uint32_t fg, uint32_t bg);

/* Draws a string left to right, 8 pixels per character. Returns the number of characters drawn. */
int text_draw(const struct gfx_surface *s, struct gfx_rect clip, int32_t x, int32_t y,
              const char *str, uint32_t fg, uint32_t bg);

#endif
