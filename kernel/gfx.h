#ifndef BRIGHT_GFX_H
#define BRIGHT_GFX_H

/*
 * Framebuffer surface (ADR 0012). The caller maps the framebuffer before use.
 */

#include <stdint.h>

#include "gfx_core.h"

struct gfx_surface {
    volatile uint32_t *pixels; /* pixel 0 of the framebuffer */
    uint32_t width;            /* pixels */
    uint32_t height;           /* pixels */
    uint32_t stride;           /* pixels per scan line (pitch / 4) */
    uint32_t format;           /* BRIGHT_FB_RGB32 or BRIGHT_FB_BGR32 */
};

/* Fills r (clipped to the surface) with a packed colour. */
void gfx_fill_rect(const struct gfx_surface *s, struct gfx_rect r, uint32_t color);

/* Reads a pixel. Returns 0 for points outside the surface. */
uint32_t gfx_get_pixel(const struct gfx_surface *s, int32_t x, int32_t y);

#endif
