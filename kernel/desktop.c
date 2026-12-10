/*
 * Scripted desktop session (ADR 0012). Draws a fixed scene and verifies it.
 * No text, no input: this stage is the graphics and window-stack foundation.
 */

#include "desktop.h"
#include "kprint.h"
#include "../common/bootinfo.h"

#define DESK_MIN_WIDTH   640u
#define DESK_MIN_HEIGHT  480u
#define DESK_TASKBAR_H   32
#define DESK_TITLE_H     24

#define WIN_ID_NOTES     1u
#define WIN_ID_TERMINAL  2u

static void put_color(const char *what, uint32_t color)
{
    kputs(what);
    kput_hex(color);
    kputs("\n");
}

static int expect_pixel(const struct gfx_surface *s, int32_t x, int32_t y, uint32_t want, const char *name)
{
    uint32_t got = gfx_get_pixel(s, x, y);

    if (got != want) {
        kputs("gfx: pixel check failed: ");
        kputs(name);
        kputs(" at ");
        kput_dec((uint64_t)x);
        kputs(",");
        kput_dec((uint64_t)y);
        kputs(" wanted ");
        kput_hex(want);
        kputs(" got ");
        kput_hex(got);
        kputs("\n");
        return -1;
    }
    return 0;
}

int desktop_session(const struct gfx_surface *s)
{
    uint32_t fmt = s->format;
    uint32_t c_back = gfx_color_pack(0x1e, 0x3a, 0x5f, fmt);
    uint32_t c_bar = gfx_color_pack(0x10, 0x18, 0x20, fmt);
    uint32_t c_title_on = gfx_color_pack(0x3a, 0x7b, 0xd5, fmt);
    uint32_t c_title_off = gfx_color_pack(0x6b, 0x7b, 0x8c, fmt);
    uint32_t c_body_a = gfx_color_pack(0xf0, 0xf0, 0xf0, fmt);
    uint32_t c_body_b = gfx_color_pack(0xe8, 0xf4, 0xe0, fmt);
    int32_t w = (int32_t)s->width;
    int32_t h = (int32_t)s->height;
    struct wm_stack stack;
    struct gfx_rect win_a;
    struct gfx_rect win_b;
    struct gfx_rect bar;
    struct gfx_rect title_a;
    struct gfx_rect title_b;
    uint32_t hit;

    if (fmt == 0) {
        kputs("desktop: no 32-bit pixel format, skipped\n");
        return 1;
    }
    if (s->width < DESK_MIN_WIDTH || s->height < DESK_MIN_HEIGHT) {
        kputs("desktop: mode too small, skipped\n");
        return 1;
    }

    win_a.x = 40;
    win_a.y = 40;
    win_a.w = 400;
    win_a.h = 260;
    win_b.x = 200;
    win_b.y = 120;
    win_b.w = 360;
    win_b.h = 220;
    bar.x = 0;
    bar.y = h - DESK_TASKBAR_H;
    bar.w = w;
    bar.h = DESK_TASKBAR_H;
    title_a.x = win_a.x;
    title_a.y = win_a.y;
    title_a.w = win_a.w;
    title_a.h = DESK_TITLE_H;
    title_b.x = win_b.x;
    title_b.y = win_b.y;
    title_b.w = win_b.w;
    title_b.h = DESK_TITLE_H;

    kputs("desktop: framebuffer ");
    kput_dec(s->width);
    kputs("x");
    kput_dec(s->height);
    kputs(" 32bpp, ");
    kputs(fmt == BRIGHT_FB_BGR32 ? "BGR" : "RGB");
    kputs(", stride ");
    kput_dec(s->stride);
    kputs(" pixels\n");

    /* Scene: background, taskbar, then windows in stacking order. */
    gfx_fill_rect(s, (struct gfx_rect){0, 0, w, h}, c_back);
    gfx_fill_rect(s, bar, c_bar);

    wm_init(&stack);
    if (wm_add(&stack, WIN_ID_NOTES, win_a) != 0 || wm_add(&stack, WIN_ID_TERMINAL, win_b) != 0) {
        kpanic("desktop: window stack setup failed");
    }
    /* Terminal starts on top, so its title strip is the focused colour. */
    gfx_fill_rect(s, win_a, c_body_a);
    gfx_fill_rect(s, title_a, c_title_off);
    gfx_fill_rect(s, win_b, c_body_b);
    gfx_fill_rect(s, title_b, c_title_on);

    /* Point inside both windows: the topmost one answers. */
    hit = wm_hit(&stack, 300, 150);
    if (hit != WIN_ID_TERMINAL || wm_top(&stack) != WIN_ID_TERMINAL) {
        kputs("wm: hit test failed before raise\n");
        return -1;
    }

    /* Raise Notes: it now answers at the shared point and gets the focused strip. */
    if (wm_raise(&stack, WIN_ID_NOTES) != 0) {
        kputs("wm: raise failed\n");
        return -1;
    }
    /* Redraw bottom to top so the new stacking order shows on screen. */
    gfx_fill_rect(s, win_b, c_body_b);
    gfx_fill_rect(s, title_b, c_title_off);
    gfx_fill_rect(s, win_a, c_body_a);
    gfx_fill_rect(s, title_a, c_title_on);

    hit = wm_hit(&stack, 300, 150);
    if (hit != WIN_ID_NOTES || wm_top(&stack) != WIN_ID_NOTES) {
        kputs("wm: hit test failed after raise\n");
        return -1;
    }
    kputs("wm: raise PASS (focus ");
    kput_dec(WIN_ID_NOTES);
    kputs(", ");
    kput_dec(stack.count);
    kputs(" windows)\n");

    /* Readback checks: every region of the scene must hold the colour drawn there. */
    if (expect_pixel(s, 5, 5, c_back, "background") != 0) return -1;
    if (expect_pixel(s, 5, h - 5, c_bar, "taskbar") != 0) return -1;
    if (expect_pixel(s, w - 1, h - DESK_TASKBAR_H - 1, c_back, "desktop edge") != 0) return -1;
    if (expect_pixel(s, 60, 50, c_title_on, "focused title") != 0) return -1;
    if (expect_pixel(s, 60, 200, c_body_a, "notes body") != 0) return -1;
    if (expect_pixel(s, 500, 300, c_body_b, "terminal body") != 0) return -1;
    if (expect_pixel(s, 500, 130, c_title_off, "unfocused title") != 0) return -1;
    if (expect_pixel(s, 300, 150, c_body_a, "overlap after raise") != 0) return -1;
    if (expect_pixel(s, w, 0, 0, "outside surface") != 0) return -1;

    kputs("gfx: pixel readback PASS\n");
    kputs("desktop: session ready, background, taskbar and 2 windows drawn\n");
    put_color("desktop: background colour ", c_back);
    return 0;
}
