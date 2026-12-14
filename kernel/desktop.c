/*
 * Scripted desktop session (ADR 0012, ADR 0013). Draws a fixed scene with four
 * applications and verifies it. No keyboard or pointer input yet.
 */

#include "desktop.h"
#include "kprint.h"
#include "text.h"
#include "font.h"
#include "apps_core.h"
#include "../common/bootinfo.h"
#include "../common/version.h"
#include "security.h"

#define DESK_MIN_WIDTH   640u
#define DESK_MIN_HEIGHT  480u
#define DESK_TASKBAR_H   32
#define DESK_TITLE_H     24

#define WIN_FILES     1u
#define WIN_SETTINGS  2u
#define WIN_MONITOR   3u
#define WIN_TERMINAL  4u

struct win_info {
    uint32_t id;
    struct gfx_rect rect;
    const char *title;
    uint32_t body;
    uint32_t text;
};

/* True if v is non-NULL and equal to want. */
static int value_is(const char *v, const char *want)
{
    if (v == NULL) {
        return 0;
    }
    while (*v != '\0' && *v == *want) {
        v++;
        want++;
    }
    return *v == *want;
}

/* Echoes an application's lines to the serial log, for the boot test and for debugging. */
static void dump_text(const char *tag, const struct app_text *t)
{
    uint32_t i;

    for (i = 0; i < t->count; i++) {
        kputs("app ");
        kputs(tag);
        kputs(": ");
        kputs(t->line[i]);
        kputs("\n");
    }
}

static void put_failed(const char *what, int32_t x, int32_t y, uint32_t want, uint32_t got)
{
    kputs("gfx: pixel check failed: ");
    kputs(what);
    kputs(" at ");
    kput_dec((uint64_t)x);
    kputs(",");
    kput_dec((uint64_t)y);
    kputs(" wanted ");
    kput_hex(want);
    kputs(" got ");
    kput_hex(got);
    kputs("\n");
}

static int expect_pixel(const struct gfx_surface *s, int32_t x, int32_t y, uint32_t want, const char *name)
{
    uint32_t got = gfx_get_pixel(s, x, y);

    if (got != want) {
        put_failed(name, x, y, want, got);
        return -1;
    }
    return 0;
}

/*
 * Draws one glyph into a cell already filled with bg, then reads every pixel back and
 * compares it with the font bits. Returns the number of foreground pixels, or -1.
 */
static int glyph_readback(const struct gfx_surface *s, int32_t x, int32_t y, char c,
                          uint32_t fg, uint32_t bg)
{
    const uint8_t *glyph = g_font8x16[text_glyph_index(c)];
    int lit = 0;
    uint32_t row;
    uint32_t col;

    text_draw_char(s, (struct gfx_rect){x, y, FONT_WIDTH, FONT_HEIGHT}, x, y, c, fg, bg);
    for (row = 0; row < FONT_HEIGHT; row++) {
        for (col = 0; col < FONT_WIDTH; col++) {
            uint32_t want = text_bit(glyph[row], col) ? fg : bg;
            uint32_t got = gfx_get_pixel(s, x + (int32_t)col, y + (int32_t)row);
            if (got != want) {
                put_failed("glyph", x + (int32_t)col, y + (int32_t)row, want, got);
                return -1;
            }
            if (want == fg) {
                lit++;
            }
        }
    }
    return lit;
}

static void draw_lines(const struct gfx_surface *s, const struct win_info *w, const struct app_text *t,
                       uint32_t body_color)
{
    struct gfx_rect clip = { w->rect.x, w->rect.y + DESK_TITLE_H, w->rect.w, w->rect.h - DESK_TITLE_H };
    uint32_t i;

    for (i = 0; i < t->count; i++) {
        text_draw(s, clip, w->rect.x + 8, w->rect.y + 32 + (int32_t)i * FONT_HEIGHT,
                  t->line[i], w->text, body_color);
    }
}

static void draw_window(const struct gfx_surface *s, const struct win_info *w, int focused,
                        uint32_t title_on, uint32_t title_off, uint32_t white, const struct app_text *t)
{
    uint32_t title = focused ? title_on : title_off;
    struct gfx_rect bar = { w->rect.x, w->rect.y, w->rect.w, DESK_TITLE_H };

    gfx_fill_rect(s, w->rect, w->body);
    gfx_fill_rect(s, bar, title);
    text_draw(s, bar, w->rect.x + 8, w->rect.y + 4, w->title, white, title);
    draw_lines(s, w, t, w->body);
}

int desktop_session(const struct gfx_surface *s, const struct app_facts *facts,
                    struct app_settings *settings, const struct sec_policy *policy)
{
    uint32_t fmt = s->format;
    uint32_t c_back = gfx_color_pack(0x1e, 0x3a, 0x5f, fmt);
    uint32_t c_bar = gfx_color_pack(0x10, 0x18, 0x20, fmt);
    uint32_t c_title_on = gfx_color_pack(0x3a, 0x7b, 0xd5, fmt);
    uint32_t c_title_off = gfx_color_pack(0x6b, 0x7b, 0x8c, fmt);
    uint32_t c_white = gfx_color_pack(0xff, 0xff, 0xff, fmt);
    uint32_t c_ink = gfx_color_pack(0x10, 0x10, 0x10, fmt);
    uint32_t c_files_body = gfx_color_pack(0xf0, 0xf0, 0xf0, fmt);
    uint32_t c_settings_body = gfx_color_pack(0xe8, 0xf4, 0xe0, fmt);
    uint32_t c_monitor_body = gfx_color_pack(0xf4, 0xf0, 0xe8, fmt);
    uint32_t c_term_body = gfx_color_pack(0x1c, 0x1c, 0x1c, fmt);
    uint32_t c_term_ink = gfx_color_pack(0xa8, 0xe8, 0xa8, fmt);
    int32_t w = (int32_t)s->width;
    int32_t h = (int32_t)s->height;
    struct wm_stack stack;
    struct win_info info[4];
    struct gfx_rect bar;
    struct app_text files;
    struct app_text sview;
    struct app_text mon;
    struct app_text term;
    uint32_t hit;
    uint32_t i;
    int lit;

    if (fmt == 0) {
        kputs("desktop: no 32-bit pixel format, skipped\n");
        return 1;
    }
    if (s->width < DESK_MIN_WIDTH || s->height < DESK_MIN_HEIGHT) {
        kputs("desktop: mode too small, skipped\n");
        return 1;
    }

    info[0] = (struct win_info){ WIN_FILES, {16, 40, 300, 180}, "Files", c_files_body, c_ink };
    info[1] = (struct win_info){ WIN_SETTINGS, {300, 40, 324, 180}, "Settings", c_settings_body, c_ink };
    info[2] = (struct win_info){ WIN_MONITOR, {16, 240, 300, 180}, "Monitor", c_monitor_body, c_ink };
    info[3] = (struct win_info){ WIN_TERMINAL, {300, 240, 324, 180}, "Terminal", c_term_body, c_term_ink };

    kputs("desktop: framebuffer ");
    kput_dec(s->width);
    kputs("x");
    kput_dec(s->height);
    kputs(" 32bpp, ");
    kputs(fmt == BRIGHT_FB_BGR32 ? "BGR" : "RGB");
    kputs(", stride ");
    kput_dec(s->stride);
    kputs(" pixels\n");

    /* Background and taskbar. */
    gfx_fill_rect(s, (struct gfx_rect){0, 0, w, h}, c_back);
    bar.x = 0;
    bar.y = h - DESK_TASKBAR_H;
    bar.w = w;
    bar.h = DESK_TASKBAR_H;
    gfx_fill_rect(s, bar, c_bar);
    text_draw(s, bar, 8, h - DESK_TASKBAR_H + 8, "Bright OS " BRIGHT_OS_VERSION_STRING, c_white, c_bar);

    /* Application content. Terminal first: it may change the settings the view shows. */
    if (sec_allowed(policy, "files", SEC_OP_FS_READ)) {
        apps_files(&files);
    } else {
        files.count = 0;
        fmt_copy(files.line[0], APP_LINE_MAX, "access denied (fs-read)");
        files.count = 1;
    }
    apps_terminal(policy, settings, facts, &term);
    apps_settings_view(settings, &sview);
    apps_monitor(facts, &mon);
    if (!value_is(settings_get(settings, "theme"), "dark")) {
        kputs("terminal: theme not changed to dark\n");
        return -1;
    }
    dump_text("files", &files);
    dump_text("terminal", &term);
    dump_text("settings", &sview);
    dump_text("monitor", &mon);
    kputs("terminal: script ran, theme set to dark\n");

    /* Stacking: Files, Monitor, Terminal, then Settings on top. */
    wm_init(&stack);
    if (wm_add(&stack, WIN_FILES, info[0].rect) != 0 ||
        wm_add(&stack, WIN_MONITOR, info[2].rect) != 0 ||
        wm_add(&stack, WIN_TERMINAL, info[3].rect) != 0 ||
        wm_add(&stack, WIN_SETTINGS, info[1].rect) != 0) {
        kpanic("desktop: window stack setup failed");
    }

    /* Hit test where Files and Settings overlap: Settings answers first. */
    hit = wm_hit(&stack, 308, 100);
    if (hit != WIN_SETTINGS || wm_top(&stack) != WIN_SETTINGS) {
        kputs("wm: hit test failed before raise\n");
        return -1;
    }
    if (wm_raise(&stack, WIN_FILES) != 0) {
        kputs("wm: raise failed\n");
        return -1;
    }
    hit = wm_hit(&stack, 308, 100);
    if (hit != WIN_FILES || wm_top(&stack) != WIN_FILES) {
        kputs("wm: hit test failed after raise\n");
        return -1;
    }
    kputs("wm: raise PASS (focus 1, 4 windows)\n");

    /* Draw bottom to top in the final stacking order; the top window is focused. */
    for (i = 0; i < stack.count; i++) {
        uint32_t id = stack.win[i].id;
        const struct app_text *t = id == WIN_FILES ? &files
                                 : id == WIN_SETTINGS ? &sview
                                 : id == WIN_MONITOR ? &mon : &term;
        uint32_t k;
        for (k = 0; k < 4; k++) {
            if (info[k].id == id) {
                draw_window(s, &info[k], id == wm_top(&stack), c_title_on, c_title_off, c_white, t);
            }
        }
    }

    /* Readback checks: each region must hold the colour drawn there. */
    if (expect_pixel(s, 5, 5, c_back, "background") != 0) return -1;
    if (expect_pixel(s, 5, h - 5, c_bar, "taskbar") != 0) return -1;
    if (expect_pixel(s, w - 1, h - DESK_TASKBAR_H - 1, c_back, "desktop edge") != 0) return -1;
    if (expect_pixel(s, 16 + 200, 40 + 2, c_title_on, "focused title") != 0) return -1;
    if (expect_pixel(s, 300 + 250, 40 + 2, c_title_off, "unfocused title") != 0) return -1;
    if (expect_pixel(s, 310, 218, c_files_body, "overlap after raise") != 0) return -1;
    if (expect_pixel(s, 16 + 234, 240 + 170, c_monitor_body, "monitor body") != 0) return -1;
    if (expect_pixel(s, w, 0, 0, "outside surface") != 0) return -1;

    /* Glyph readback: the 'F' of the focused Files title matches the font bits. */
    lit = glyph_readback(s, 16 + 8, 40 + 4, 'F', c_white, c_title_on);
    if (lit <= 0) {
        kputs("text: glyph readback failed\n");
        return -1;
    }
    kputs("text: glyph 'F' readback PASS (");
    kput_dec((uint64_t)lit);
    kputs(" pixels)\n");

    kputs("gfx: pixel readback PASS\n");
    kputs("desktop: session ready, taskbar and 4 windows drawn\n");
    return 0;
}
