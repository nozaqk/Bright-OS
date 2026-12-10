/*
 * Text drawing (ADR 0013). Glyph bits come from the generated font table.
 */

#include "text.h"
#include "font.h"
#include "apps_core.h"

void text_draw_char(const struct gfx_surface *s, struct gfx_rect clip, int32_t x, int32_t y,
                    char c, uint32_t fg, uint32_t bg)
{
    const uint8_t *glyph = g_font8x16[text_glyph_index(c)];
    uint32_t row;
    uint32_t col;

    for (row = 0; row < FONT_HEIGHT; row++) {
        for (col = 0; col < FONT_WIDTH; col++) {
            int32_t px = x + (int32_t)col;
            int32_t py = y + (int32_t)row;
            uint32_t color = text_bit(glyph[row], col) ? fg : bg;

            if (!gfx_rect_contains(clip, px, py)) {
                continue;
            }
            if (px < 0 || py < 0 || (uint32_t)px >= s->width || (uint32_t)py >= s->height) {
                continue;
            }
            s->pixels[(uint64_t)(uint32_t)py * s->stride + (uint32_t)px] = color;
        }
    }
}

int text_draw(const struct gfx_surface *s, struct gfx_rect clip, int32_t x, int32_t y,
              const char *str, uint32_t fg, uint32_t bg)
{
    int drawn = 0;

    while (*str != '\0') {
        text_draw_char(s, clip, x, y, *str, fg, bg);
        x += FONT_WIDTH;
        str++;
        drawn++;
    }
    return drawn;
}
