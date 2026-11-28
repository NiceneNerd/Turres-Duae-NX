/* The settings menu and FPS counter for the Two Towers port (overlay.h). The ROTK/Sonic Riders
 * original is a Dear ImGui menu (runtime/src/menu.cpp, not vendored here); this is a small
 * self-contained C replacement drawn in software into a 1280x720 premultiplied-RGBA image that
 * the backends composite over the presented picture (host/render_gl.c, switch/render_deko.c).
 *
 * Hold Minus (Switch) / F1 or Back (desktop) for half a second to open; while it is open the game
 * sees a neutral controller (overlay_input returns 1). D-pad up/down moves, left/right changes a
 * value, A chooses, B or holding Minus again closes. Changes are applied and saved at once
 * (settings_apply), so the menu is the real settings mechanism on the console; the SR_* lines in
 * env.txt only override the saved file at start-up, so a value set here wins after env.txt drops it.
 *
 * Everything runs on the render thread (which also pumps input), except overlay_set_fps and
 * overlay_set_banner. The image is cleared and redrawn on every change; box gets the content
 * rectangle (empty when nothing is shown) and version changes with the pixels — the Switch backend
 * uploads the union of the old and new boxes, so the pixels outside box must really be zero.
 *
 * MPL-2.0 (the port's license); the font is public domain (overlay_font.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"
#include "settings.h"
#include "overlay.h"
#include "overlay_font.h"

static uint8_t g_img[OVERLAY_W * OVERLAY_H * 4];  /* premultiplied RGBA */
static unsigned g_version;                        /* changes whenever the pixels do */
static int g_box[4];                              /* content rect x0,y0,x1,y1 (empty: x0 >= x1) */

static int g_open;                                /* the menu is up */
static int g_sel;                                 /* selected row */
static unsigned g_prev;                           /* OV_* bits of the previous poll (press detection) */
static uint64_t g_menu_t0;                        /* when OV_MENU went down (0 = not held) */
static int g_menu_armed = 1;                      /* OV_MENU may start a hold again */
static volatile float g_fps;                      /* overlay_set_fps, any thread */
static uint64_t g_fps_drawn_ns;                   /* last time the counter was redrawn */
static char g_banner[160];                        /* overlay_set_banner */
static unsigned g_banner_seq;                     /* bumped by overlay_set_banner */
static unsigned g_banner_drawn;
static int g_req_shot, g_req_ctrl, g_req_quit;
static float g_mouse_x, g_mouse_y;

/* ---- drawing ------------------------------------------------------------ */

static void box_add(int x0, int y0, int x1, int y1) {
    if (x1 <= x0 || y1 <= y0) return;
    if (g_box[0] >= g_box[2]) memcpy(g_box, (int[4]){x0, y0, x1, y1}, sizeof g_box);
    else {
        if (x0 < g_box[0]) g_box[0] = x0;
        if (y0 < g_box[1]) g_box[1] = y0;
        if (x1 > g_box[2]) g_box[2] = x1;
        if (y1 > g_box[3]) g_box[3] = y1;
    }
}

/* premultiplied source-over onto g_img */
static void fill_rect(int x0, int y0, int x1, int y1, unsigned r, unsigned g, unsigned b, unsigned a) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > OVERLAY_W) x1 = OVERLAY_W;
    if (y1 > OVERLAY_H) y1 = OVERLAY_H;
    if (x1 <= x0 || y1 <= y0 || a == 0) return;
    box_add(x0, y0, x1, y1);
    unsigned ia = 255 - a;
    for (int y = y0; y < y1; y++) {
        uint8_t* p = g_img + ((size_t)y * OVERLAY_W + x0) * 4;
        for (int x = x0; x < x1; x++, p += 4) {
            p[0] = (uint8_t)((r * a + (unsigned)p[0] * ia) / 255);
            p[1] = (uint8_t)((g * a + (unsigned)p[1] * ia) / 255);
            p[2] = (uint8_t)((b * a + (unsigned)p[2] * ia) / 255);
            p[3] = (uint8_t)(a + (unsigned)p[3] * ia / 255);
        }
    }
}

static void draw_text(int x, int y, const char* s, int scale, unsigned r, unsigned g, unsigned b, unsigned a) {
    for (; *s; s++, x += 8 * scale) {
        const unsigned char* gl = font8x8_basic[(unsigned char)*s & 0x7F];
        for (int row = 0; row < 8; row++)
            for (int col = 0; col < 8; col++)
                if (gl[row] & (1u << col))
                    fill_rect(x + col * scale, y + row * scale, x + (col + 1) * scale, y + (row + 1) * scale, r, g, b, a);
    }
}

static int text_w(const char* s, int scale) { return (int)strlen(s) * 8 * scale; }

/* ---- the menu's items ---------------------------------------------------- */

enum {
    IT_SCREEN, IT_FPS, IT_FOV, IT_HUD, IT_MOVIE, IT_BG, IT_SKIPS,
#ifdef __SWITCH__
    IT_RES, IT_GPU, IT_SHOT, IT_CTRL,
#else
    IT_FULLSCREEN, IT_SHOT, IT_QUIT,
#endif
    IT_CLOSE, IT_N
};
static const struct { const char* label; int kind; } k_items[] = {
    {"Screen", IT_SCREEN},
    {"FPS counter", IT_FPS},
    {"Field of view", IT_FOV},
    {"HUD placement (wide)", IT_HUD},
    {"Movies (wide)", IT_MOVIE},
    {"Menu backgrounds (wide)", IT_BG},
    {"Movie skipping", IT_SKIPS},
#ifdef __SWITCH__
    {"Resolution", IT_RES},
    {"Handheld GPU 384 MHz", IT_GPU},
    {"Save screenshot", IT_SHOT},
    {"Controllers", IT_CTRL},
#else
    {"Fullscreen window", IT_FULLSCREEN},
    {"Save screenshot", IT_SHOT},
    {"Quit game", IT_QUIT},
#endif
    {"Save & close", IT_CLOSE},
};
#define N_ITEMS ((int)(sizeof k_items / sizeof k_items[0]))

/* the panel's layout, shared by drawing and the mouse hit test */
#define PANEL_X0 160
#define PANEL_Y0 60
#define PANEL_X1 1120
#define PANEL_Y1 660
#define ROW_Y0 150
#define ROW_H 44
#define ROW_X0 (PANEL_X0 + 40)
#define ROW_X1 (PANEL_X1 - 40)

static void item_value(int kind, char* out, size_t n) {
    switch (kind) {
    case IT_SCREEN: snprintf(out, n, "%s", settings_screen_name(g_settings.screen)); break;
    case IT_FPS: snprintf(out, n, "%s", g_settings.show_fps ? "on" : "off"); break;
    case IT_FOV: snprintf(out, n, "%d%%  (< >)", g_settings.fov); break;
    case IT_HUD: snprintf(out, n, "%s", g_settings.hud_edges ? "at the screen edges" : "4:3 in the middle"); break;
    case IT_MOVIE: snprintf(out, n, "%s", g_settings.movie_fill ? "filling the screen" : "4:3 letterboxed"); break;
    case IT_BG: snprintf(out, n, "%s", g_settings.bg_zoom ? "zoomed, cropped" : "stretched"); break;
    case IT_SKIPS: snprintf(out, n, "%s", g_settings.allow_all_movie_skips ? "every movie skippable" : "the game's own"); break;
#ifdef __SWITCH__
    case IT_RES: snprintf(out, n, "%s", settings_resolution_name(g_settings.resolution)); break;
    case IT_GPU: snprintf(out, n, "%s", g_settings.handheld_gpu ? "384 MHz" : "system default"); break;
#else
    case IT_FULLSCREEN: snprintf(out, n, "%s", g_settings.fullscreen ? "on" : "off"); break;
#endif
    case IT_SHOT: snprintf(out, n, "choose"); break;
#ifdef __SWITCH__
    case IT_CTRL: snprintf(out, n, "choose"); break;
#else
    case IT_QUIT: snprintf(out, n, "choose"); break;
#endif
    case IT_CLOSE: snprintf(out, n, "B / Minus"); break;
    default: snprintf(out, n, "?"); break;
    }
}

static void cycle_val(int* v, int lo, int hi, int dir) {
    *v += dir;
    if (*v > hi) *v = lo;
    if (*v < lo) *v = hi;
}

/* change the item's value (dir -1/0/+1; 0 = activate) */
static void item_change(int kind, int dir) {
    int changed = 1;
    switch (kind) {
    case IT_SCREEN:
#ifdef __SWITCH__
        cycle_val(&g_settings.screen, SCREEN_4_3, SCREEN_WIDE, dir ? dir : 1);
        if (g_settings.screen == SCREEN_REMOVED_2) g_settings.screen = SCREEN_WIDE;
#else
        cycle_val(&g_settings.screen, SCREEN_4_3, SCREEN_FIT, dir ? dir : 1);
        if (g_settings.screen == SCREEN_REMOVED_2) g_settings.screen = SCREEN_WIDE;
#endif
        break;
    case IT_FPS: g_settings.show_fps = !g_settings.show_fps; break;
    case IT_FOV:
        g_settings.fov += dir ? dir * 5 : 5;
        if (g_settings.fov > FOV_MAX) g_settings.fov = FOV_MIN;
        if (g_settings.fov < FOV_MIN) g_settings.fov = FOV_MAX;
        break;
    case IT_HUD: g_settings.hud_edges = !g_settings.hud_edges; break;
    case IT_MOVIE: g_settings.movie_fill = !g_settings.movie_fill; break;
    case IT_BG: g_settings.bg_zoom = !g_settings.bg_zoom; break;
    case IT_SKIPS: g_settings.allow_all_movie_skips = !g_settings.allow_all_movie_skips; break;
#ifdef __SWITCH__
    case IT_RES: cycle_val(&g_settings.resolution, RES_1X, RES_2X, dir ? dir : 1); break;
    case IT_GPU: g_settings.handheld_gpu = !g_settings.handheld_gpu; break;
#else
    case IT_FULLSCREEN: g_settings.fullscreen = !g_settings.fullscreen; break;
#endif
    case IT_SHOT: g_req_shot = 1; changed = 0; break;
#ifdef __SWITCH__
    case IT_CTRL: g_req_ctrl = 1; changed = 0; break;
#else
    case IT_QUIT: g_req_quit = 1; g_open = 0; changed = 0; break;
#endif
    case IT_CLOSE: g_open = 0; break;
    }
    if (changed) settings_apply();  /* applies, logs and saves settings.ini */
}

/* ---- the image ------------------------------------------------------------ */

static void redraw(void) {
    memset(g_img, 0, sizeof g_img);
    g_box[0] = g_box[1] = 0;
    g_box[2] = g_box[3] = 0;
    if (g_open) {
        fill_rect(PANEL_X0, PANEL_Y0, PANEL_X1, PANEL_Y1, 16, 24, 56, 225);            /* panel */
        fill_rect(PANEL_X0, PANEL_Y0, PANEL_X1, PANEL_Y0 + 3, 90, 140, 255, 255);        /* border */
        fill_rect(PANEL_X0, PANEL_Y1 - 3, PANEL_X1, PANEL_Y1, 90, 140, 255, 255);
        fill_rect(PANEL_X0, PANEL_Y0, PANEL_X0 + 3, PANEL_Y1, 90, 140, 255, 255);
        fill_rect(PANEL_X1 - 3, PANEL_Y0, PANEL_X1, PANEL_Y1, 90, 140, 255, 255);
        draw_text(PANEL_X0 + 40, PANEL_Y0 + 24, "SETTINGS", 3, 235, 240, 255, 255);
        draw_text(PANEL_X1 - 40 - text_w("The Two Towers port", 1), PANEL_Y0 + 34, "The Two Towers port", 1,
                  150, 170, 220, 255);
        for (int i = 0; i < N_ITEMS; i++) {
            int y = ROW_Y0 + i * ROW_H;
            if (i == g_sel)
                fill_rect(ROW_X0 - 8, y + 2, ROW_X1 + 8, y + ROW_H - 2, 70, 110, 220, 160); /* selection */
            char val[96];
            item_value(k_items[i].kind, val, sizeof val);
            draw_text(ROW_X0, y + 12, k_items[i].label, 2, i == g_sel ? 255 : 205, i == g_sel ? 255 : 215,
                      i == g_sel ? 255 : 235, 255);
            draw_text(ROW_X1 - text_w(val, 2), y + 12, val, 2, 140, 220, 160, 255);
        }
        draw_text(PANEL_X0 + 40, PANEL_Y1 - 34, "D-pad: move   left/right: change   A: choose   B or Minus (hold): close",
                  1, 150, 170, 220, 255);
    }
    if (g_settings.show_fps && g_fps > 0.0f) {
        char t[32];
        snprintf(t, sizeof t, "%.1f fps", (double)g_fps);
        int w = text_w(t, 2);
        fill_rect(6, 6, 6 + w + 12, 6 + 20 + 8, 0, 0, 0, 160);
        draw_text(12, 10, t, 2, 120, 255, 140, 255);
    }
    if (g_banner[0]) {
        int w = text_w(g_banner, 2);
        int x = (OVERLAY_W - w) / 2;
        fill_rect(x - 10, 6, x + w + 10, 6 + 24 + 8, 0, 0, 0, 160);
        draw_text(x, 10, g_banner, 2, 255, 230, 120, 255);
    }
    g_version++;
}

/* ---- overlay.h ------------------------------------------------------------ */

int overlay_input(unsigned held) {
    uint64_t now = platform_now_ns();
    /* hold OV_MENU half a second to open/close (re-armed only after a release) */
    if (held & OV_MENU) {
        if (g_menu_armed) {
            g_menu_armed = 0;
            g_menu_t0 = now;
        } else if (g_menu_t0 && now - g_menu_t0 >= 500000000ull) {
            g_menu_t0 = 0;
            g_open = !g_open;
            redraw();
            rt_log("[overlay] settings menu %s", g_open ? "open" : "closed");
        }
    } else {
        g_menu_armed = 1;
        g_menu_t0 = 0;
    }
    if (g_open) {
        unsigned pressed = held & ~g_prev;
        if (pressed & OV_UP) { g_sel = (g_sel + N_ITEMS - 1) % N_ITEMS; redraw(); }
        if (pressed & OV_DOWN) { g_sel = (g_sel + 1) % N_ITEMS; redraw(); }
        if (pressed & OV_LEFT) { item_change(k_items[g_sel].kind, -1); redraw(); }
        if (pressed & OV_RIGHT) { item_change(k_items[g_sel].kind, 1); redraw(); }
        if (pressed & OV_ACCEPT) { item_change(k_items[g_sel].kind, 0); redraw(); }
        if (pressed & OV_BACK) { g_open = 0; redraw(); }
    }
    g_prev = held;
    /* the FPS counter redraws at most twice a second (overlay_set_fps is called per frame) */
    if (g_settings.show_fps && g_fps > 0.0f && now - g_fps_drawn_ns >= 500000000ull) {
        g_fps_drawn_ns = now;
        redraw();
    }
    if (g_banner_seq != g_banner_drawn) {
        g_banner_drawn = g_banner_seq;
        redraw();
    }
    return g_open;
}

const uint8_t* overlay_image(unsigned* version, int box[4]) {
    if (version) *version = g_version;
    if (box) memcpy(box, g_box, sizeof g_box);
    return g_img;
}

void overlay_set_fps(float fps) { g_fps = fps; }

void overlay_set_banner(const char* text) {
    if (!text) text = "";
    strncpy(g_banner, text, sizeof g_banner - 1);
    g_banner[sizeof g_banner - 1] = 0;
    g_banner_seq++;
}

int overlay_take_screenshot_request(void) { int r = g_req_shot; g_req_shot = 0; return r; }
void overlay_request_screenshot(void) { g_req_shot = 1; }
int overlay_take_controllers_request(void) { int r = g_req_ctrl; g_req_ctrl = 0; return r; }
int overlay_take_quit_request(void) { int r = g_req_quit; g_req_quit = 0; return r; }
void overlay_request_quit(void) { g_req_quit = 1; }
int overlay_menu_open(void) { return g_open; }
void overlay_menu_toggle(void) { g_open = !g_open; redraw(); }

/* PC mouse / touch: hit-test the rows (the layout above) */
static int row_at(float x, float y) {
    if (!g_open || x < ROW_X0 - 8 || x > ROW_X1 + 8) return -1;
    int i = ((int)y - ROW_Y0) / ROW_H;
    return i >= 0 && i < N_ITEMS ? i : -1;
}
void overlay_mouse_pos(float x, float y) { g_mouse_x = x; g_mouse_y = y; }
void overlay_mouse_button(int button, int down) {
    if (button != 0 || !down || !g_open) return;
    int i = row_at(g_mouse_x, g_mouse_y);
    if (i >= 0) {
        g_sel = i;
        item_change(k_items[i].kind, 0);
        redraw();
    }
}
void overlay_mouse_wheel(float dx, float dy) {
    (void)dx;
    if (!g_open || !dy) return;
    g_sel = (g_sel + N_ITEMS + (dy < 0 ? 1 : -1)) % N_ITEMS;
    redraw();
}
void overlay_pointer(float x, float y, int down) {
    overlay_mouse_pos(x, y);
    overlay_mouse_button(0, down);
}
