/*
 * Pure graphics helpers (ADR 0012). See gfx_core.h.
 */

#include "gfx_core.h"
#include "../common/bootinfo.h"

static int32_t max32(int32_t a, int32_t b) { return a > b ? a : b; }
static int32_t min32(int32_t a, int32_t b) { return a < b ? a : b; }

struct gfx_rect gfx_rect_intersect(struct gfx_rect a, struct gfx_rect b)
{
    struct gfx_rect r;
    int32_t x0 = max32(a.x, b.x);
    int32_t y0 = max32(a.y, b.y);
    int32_t x1 = min32(a.x + a.w, b.x + b.w);
    int32_t y1 = min32(a.y + a.h, b.y + b.h);

    if (a.w <= 0 || a.h <= 0 || b.w <= 0 || b.h <= 0 || x1 <= x0 || y1 <= y0) {
        r.x = 0;
        r.y = 0;
        r.w = 0;
        r.h = 0;
        return r;
    }
    r.x = x0;
    r.y = y0;
    r.w = x1 - x0;
    r.h = y1 - y0;
    return r;
}

int gfx_rect_contains(struct gfx_rect r, int32_t x, int32_t y)
{
    if (r.w <= 0 || r.h <= 0) {
        return 0;
    }
    return x >= r.x && y >= r.y && x - r.x < r.w && y - r.y < r.h;
}

uint32_t gfx_color_pack(uint8_t r, uint8_t g, uint8_t b, uint32_t fmt)
{
    uint32_t c = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;

    if (fmt == BRIGHT_FB_BGR32) {
        /* Little-endian word: byte 0 = B, byte 1 = G, byte 2 = R. */
        return c;
    }
    if (fmt == BRIGHT_FB_RGB32) {
        /* Little-endian word: byte 0 = R, byte 1 = G, byte 2 = B. */
        return ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
    }
    return 0;
}

void wm_init(struct wm_stack *s)
{
    s->count = 0;
}

int wm_add(struct wm_stack *s, uint32_t id, struct gfx_rect rect)
{
    uint32_t i;

    if (id == 0 || s->count >= WM_MAX_WINDOWS) {
        return -1;
    }
    for (i = 0; i < s->count; i++) {
        if (s->win[i].id == id) {
            return -1;
        }
    }
    s->win[s->count].id = id;
    s->win[s->count].rect = rect;
    s->count++;
    return 0;
}

static int wm_find(const struct wm_stack *s, uint32_t id)
{
    uint32_t i;

    for (i = 0; i < s->count; i++) {
        if (s->win[i].id == id) {
            return (int)i;
        }
    }
    return -1;
}

int wm_remove(struct wm_stack *s, uint32_t id)
{
    int at = wm_find(s, id);
    uint32_t i;

    if (at < 0) {
        return -1;
    }
    for (i = (uint32_t)at; i + 1 < s->count; i++) {
        s->win[i] = s->win[i + 1];
    }
    s->count--;
    return 0;
}

int wm_raise(struct wm_stack *s, uint32_t id)
{
    int at = wm_find(s, id);
    struct wm_window moved;
    uint32_t i;

    if (at < 0) {
        return -1;
    }
    moved = s->win[at];
    for (i = (uint32_t)at; i + 1 < s->count; i++) {
        s->win[i] = s->win[i + 1];
    }
    s->win[s->count - 1] = moved;
    return 0;
}

uint32_t wm_hit(const struct wm_stack *s, int32_t x, int32_t y)
{
    uint32_t i = s->count;

    while (i > 0) {
        i--;
        if (gfx_rect_contains(s->win[i].rect, x, y)) {
            return s->win[i].id;
        }
    }
    return 0;
}

uint32_t wm_top(const struct wm_stack *s)
{
    return s->count == 0 ? 0 : s->win[s->count - 1].id;
}
