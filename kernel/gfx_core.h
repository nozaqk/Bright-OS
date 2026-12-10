#ifndef BRIGHT_GFX_CORE_H
#define BRIGHT_GFX_CORE_H

/*
 * Pure graphics helpers (ADR 0012): rectangles, colour packing and a z-ordered
 * window stack. No kernel headers, so the host unit tests build this file.
 */

#include <stdint.h>

struct gfx_rect {
    int32_t x;
    int32_t y;
    int32_t w; /* pixels, may be zero (empty) */
    int32_t h;
};

/* Intersection of a and b. Empty results have w == 0 and h == 0. */
struct gfx_rect gfx_rect_intersect(struct gfx_rect a, struct gfx_rect b);

/* Returns 1 if (x, y) lies inside r, 0 otherwise (empty rectangles contain nothing). */
int gfx_rect_contains(struct gfx_rect r, int32_t x, int32_t y);

/*
 * Packs an 8-bit-per-channel colour into the 32-bit word written to a framebuffer.
 * fmt is BRIGHT_FB_RGB32 or BRIGHT_FB_BGR32 (see common/bootinfo.h). Returns 0 for
 * an unknown format; callers must not draw with it.
 */
uint32_t gfx_color_pack(uint8_t r, uint8_t g, uint8_t b, uint32_t fmt);

#define WM_MAX_WINDOWS 8u

struct wm_window {
    uint32_t id;        /* non-zero */
    struct gfx_rect rect;
};

/* Stack of windows. Index 0 is the bottom, count - 1 the top (focused) window. */
struct wm_stack {
    uint32_t count;
    struct wm_window win[WM_MAX_WINDOWS];
};

void wm_init(struct wm_stack *s);

/* Adds a window on top. Returns 0, or -1 if full, id is 0 or id already present. */
int wm_add(struct wm_stack *s, uint32_t id, struct gfx_rect rect);

/* Moves window id to the top. Returns 0, or -1 if it is not present. */
int wm_raise(struct wm_stack *s, uint32_t id);

/* Removes window id, keeping the order of the others. Returns 0, or -1 if absent. */
int wm_remove(struct wm_stack *s, uint32_t id);

/*
 * Topmost window containing (x, y), or 0 if none. Window ids are never 0.
 */
uint32_t wm_hit(const struct wm_stack *s, int32_t x, int32_t y);

/* Top (focused) window id, or 0 if the stack is empty. */
uint32_t wm_top(const struct wm_stack *s);

#endif
