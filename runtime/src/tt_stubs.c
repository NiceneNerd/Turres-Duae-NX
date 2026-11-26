/* The few runtime interfaces that the kept runtime files still ask of the Sonic-Riders-only modules
 * (settings.c, netplay.c, mods*, game_mods.c, update_check.c, frame_pacing.c) plus the parts of
 * the platform contract this game does not use yet. Each stub is the neutral answer; nothing here
 * decides game behaviour.
 *
 * Forked from the ROTK port's runtime/src/rotk_stubs.c (MPL-2.0, see docs/PROVENANCE.md). */
#include <stdint.h>

#include "runtime.h"

/* ---- frame_pacing.c ---- */
void rt_host_pause(int on) { rt_clock_hold(on); }  /* the time base stops while the host is paused */

/* ---- netplay.c ---- */
int netplay_in_session(void) { return 0; }
int netplay_view_player(void) { return 0; }
int netplay_online_save(void) { return 0; }
int netplay_ports(void) { return 1; }
void netplay_init(void) {}
void netplay_connect(void) {}
void netplay_latch(GcPad* pads) { (void)pads; }  /* si.c hands the live controllers straight through */

/* ---- game_mods.c (gx_render.c calls game_mods_frame once a presented frame) ---- */
void game_mods_linked(void) {}
void game_mods_apply(void) {}
void game_mods_frame(void) {}

/* ---- mods.c (disc.c asks whether the mods folder supplies the whole file system) ---- */
uint64_t mods_base(void) { return ~0ull; }  /* past any disc offset: nothing comes from mods */
size_t mods_read(uint64_t off, void* dst, size_t n) { (void)off; (void)dst; (void)n; return 0; }
void mods_build_fst(uint8_t** fst, uint32_t* size) { (void)fst; (void)size; }

/* ---- overlay.h (the Dear ImGui settings menu, not part of this build) ---- */
int overlay_input(unsigned held) { (void)held; return 0; }
const uint8_t* overlay_image(unsigned* version, int box[4]) { (void)version; (void)box; return 0; }
void overlay_set_fps(float fps) { (void)fps; }
void overlay_set_banner(const char* text) { (void)text; }
int overlay_take_screenshot_request(void) { return 0; }
int overlay_take_controllers_request(void) { return 0; }
int overlay_take_quit_request(void) { return 0; }
int overlay_menu_open(void) { return 0; }
void overlay_mouse_pos(float x, float y) { (void)x; (void)y; }
void overlay_mouse_button(int button, int down) { (void)button; (void)down; }
void overlay_mouse_wheel(float dx, float dy) { (void)dx; (void)dy; }

/* ---- update_check.c ---- */
void update_check_start(void) {}
const char* update_available(void) { return 0; }
const char* update_notes(void) { return 0; }
