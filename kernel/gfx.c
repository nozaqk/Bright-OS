/*
 * Framebuffer drawing (ADR 0012). Writes go straight to the framebuffer.
 */

#include "gfx.h"

void gfx_fill_rect(const struct gfx_surface *s, struct gfx_rect r, uint32_t color)
{
    struct gfx_rect bounds;
    struct gfx_rect c;
    int32_t x;
    int32_t y;

    bounds.x = 0;
    bounds.y = 0;
    bounds.w = (int32_t)s->width;
    bounds.h = (int32_t)s->height;
    c = gfx_rect_intersect(r, bounds);

    for (y = c.y; y < c.y + c.h; y++) {
        volatile uint32_t *row = s->pixels + (uint64_t)y * s->stride;
        for (x = c.x; x < c.x + c.w; x++) {
            row[x] = color;
        }
    }
}

uint32_t gfx_get_pixel(const struct gfx_surface *s, int32_t x, int32_t y)
{
    if (x < 0 || y < 0 || (uint32_t)x >= s->width || (uint32_t)y >= s->height) {
        return 0;
    }
    return s->pixels[(uint64_t)(uint32_t)y * s->stride + (uint32_t)x];
}
