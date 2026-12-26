// Physical controls for DoDonPachi Blissful Death (1.0.8).
// The game is the arcade's 68000 program translated to native code. Once per frame of play the iOS layer calls
// game+0x118c4 (touches -> the emulated input port and the ship's movement) and then game+0xbb88 (one arcade frame).
// Both are hooked at their first instruction (the replaced 8 bytes run from a trampoline before the image):
//  - 0x118c4: the game's own function runs first (touch screen), then the Vita's buttons are added:
//      port byte 0xc08001 of the emulated memory, active low: 0x01 START, 0x20 A (shot; held = laser), 0x40 B (bomb / hyper),
//      0x80 C (automatic shot); the arcade's stick bits are still read but iOS no longer moves the ship with them;
//      ship movement of the frame in 1/64 px at 0x1697c98 (right +) and 0x1697c9c (up +), taken as it is.
//    (Checked by running the translated program in a CPU emulator: 64 for 20 frames moved the ship exactly 20 px.)
//  - 0xbb88: only timed (game.c prints the cost of the 68000 program).
#include <string.h>
#include <stdio.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <kubridge.h>
#include "objc.h"
#include "ds.h"

#define G(a) (g_base + (a) - g_vmbase)
#define G32(a) (*(volatile int32_t *)G(a))
enum { P_SHOT_A = 0x20, P_BOMB = 0x40, P_SHOT_C = 0x80 };

static uint32_t g_frame, g_play_tick = 0x80000000u;   // input frames; last one in which the play code ran
static uint32_t g_buttons_now; static int g_dirx, g_diry, g_physical = 1, g_autoshot, g_pause_req;
extern uint32_t ov_btn(int); extern int ov_is_open(void);
int pad_in_play(void) { return g_frame - g_play_tick < 4; }

// ---- state of the game ----
static int scene(void) { return G32(A_SCENE); }
static uint8_t *play_state(void) {   // gameplay scene object (NULL outside it)
  uint32_t p = *(volatile uint32_t *)G(A_PLAY);
  return p && !(p & 3) && scene() == 3 ? (uint8_t *)(uintptr_t)p : NULL;
}
static int play_mode(void) { uint8_t *p = play_state(); return p ? *(volatile int32_t *)(p + 0x14) : -1; }
int pad_run_active(void) { return play_state() != NULL; }          // the whole run: 444 MHz, no menu clock
int pad_epilogue(void) { return scene() == 19; }   // the story texts after stage 5, with "Keep playing?" and the endings (then scene 3 again: loop 2 or Game Over)
int pad_game_paused(void) { return play_mode() == 1; }
int pad_quit_dialog(void) { return play_mode() == 2; }
int pad_continue_dialog(void) { return play_mode() == 3; }
int pad_game_running(void) { return play_mode() == 0; }
int pad_can_pause(void) { return pad_in_play() && play_mode() == 0; }
int pad_pointer_mode(void) { return !pad_in_play(); }
int pad_idle_in_run(void) { return 0; }
int pad_layout(void) { return G32(A_LAYOUT); }
void pad_request_pause(void) { g_pause_req = 1; }

// ---- touch buttons hidden while the physical controls are used ----
// Layout 4 = gameplay: records 0 LASER / SHOT, 1 BOMB, 2 SHOT OFF, 3 PAUSE, 0x30 bytes each; halfword +0 = drawn and
// touchable (0x117f0 draws, 0x118c4 reads).
static uint16_t g_icon_saved[4]; static int g_icons_hidden;
static volatile uint8_t *icon_rec(int i) {
  uint32_t *t = (uint32_t *)G(A_LAYOUTS + 4 * 8); if ((int)t[1] <= i || !t[0]) return NULL;
  return (volatile uint8_t *)(uintptr_t)(t[0] + i * 0x30);
}
static void icons_set(int hide) {
  if (hide == g_icons_hidden) return;
  for (int i = 0; i < 4; i++) {
    volatile uint16_t *e = (volatile uint16_t *)icon_rec(i); if (!e) continue;
    if (hide) { g_icon_saved[i] = *e; *e = 0; } else if (g_icon_saved[i]) *e = g_icon_saved[i];
  }
  g_icons_hidden = hide; dslogv("controls: touch buttons %s", hide ? "hidden" : "shown");
}
void pad_set_physical(int p) {
  if (p == g_physical) return;
  g_physical = p; dslogv("controls: %s", p ? "physical" : "touch screen");
}
int pad_physical(void) { return g_physical; }
int pad_autoshot_on(void) { return g_autoshot; }
void pad_set_autoshot(int on) { g_autoshot = on; }
void pad_orient_changed(void) { extern int gfx_orient(void); pad_set_autoshot(gfx_orient() ? 1 : 0); }

static int laser_on(void) {   // game+0xc500: byte of the emulated memory that tells that the laser is on
  uint32_t (*f)(void) = (uint32_t (*)(void))(G(0xc500) | 1);
  return (f() & 0xff) != 0;
}
// ---- ship speed: the arcade's ----
// The iOS version kept the arcade program's speed of the ship, but replaced the instruction that used it with the finger's
// movement (68000 program 0x27778). Player structure at 0x2a8ca of the emulated memory:
//   +0x39 = normal speed of the ship (22 = TYPE-A, 18 = TYPE-B), +0x38 = speed with the laser (Shotia 9, 9; the others 16, 15),
//   +0x1a = speed now: with the laser it goes down 1 every 4 frames; +6 during a bomb. Bit 5 of +0 = back to normal this frame.
// Step in 1/64 px = (component of the direction * speed) >> 4, as the arcade (compared with the Xbox 360 "White Label" code,
// same speed table): straight up/down 179, left/right 119, diagonal 125 (vertical) and 84 (horizontal).
#define A_PLAYER 0x2a8ca
static void ship_step(uint32_t ram, int dx, int dy, int *mx, int *my) {
  extern int ov_test_speed(int *, int *);
  volatile uint8_t *p = (volatile uint8_t *)(uintptr_t)(ram + A_PLAYER);
  int sp = (p[0] & 0x20) ? p[0x39] : p[0x1a], n = 0, l = 0;
  if (ov_test_speed(&n, &l)) {     // test_speed=N,L of options.txt (tests only): fixed speeds in the same units as +0x1a
    sp = laser_on() ? l : n; }
  *mx = dx * (((dy ? 84 : 119) * sp) >> 4);
  *my = dy * (((dx ? 125 : 179) * sp) >> 4);
}
// ---- called by input.c once per frame ----
void pad_update(uint32_t buttons, int lx, int ly) {
  static uint32_t prev; g_frame++;
  int dx = 0, dy = 0;
  uint32_t dpad = buttons & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_UP | SCE_CTRL_DOWN);
  if (dpad) {                      // the d-pad has priority over the stick
    if (buttons & SCE_CTRL_LEFT) dx = -1; else if (buttons & SCE_CTRL_RIGHT) dx = 1;
    if (buttons & SCE_CTRL_UP) dy = 1; else if (buttons & SCE_CTRL_DOWN) dy = -1;
  } else {                         // stick: 8 directions by angle (45 degree sectors), round dead zone
    int ax = lx - 128, ay = ly - 128, aax = ax < 0 ? -ax : ax, aay = ay < 0 ? -ay : ay;
    if (ax * ax + ay * ay > 56 * 56) {
      if (aax * 1000 > aay * 414) dx = ax < 0 ? -1 : 1;   // tan(22.5) = 0.414
      if (aay * 1000 > aax * 414) dy = ay < 0 ? 1 : -1;
    }
  }
  if (buttons & SCE_CTRL_SELECT) { buttons = 0; dx = dy = 0; }   // SELECT combos are for the port
  uint32_t pressed = buttons & ~prev; prev = buttons;
  g_dirx = dx; g_diry = dy; g_buttons_now = buttons;
  if (pad_in_play() && !ov_is_open()) {
    if (ov_btn(3) && (pressed & ov_btn(3))) { g_autoshot = !g_autoshot; dslogv("controls: Auto Shot %s", g_autoshot ? "on" : "off"); }
    if (ov_btn(4) && (pressed & ov_btn(4)) && g_autoshot) {   // Shot Change: what the automatic fire uses, as the touch button
      volatile uint8_t *t = (volatile uint8_t *)G(A_LASER_TOGGLE); *t ^= 1; dslogv("controls: Shot Change -> %s", *t ? "laser" : "shot"); }
  }
  if (!ov_is_open()) { extern void records_buttons(uint32_t); records_buttons(pressed); }
  if (!play_state()) icons_set(0);   // left as the game had them
  static int ls = -99, lm = -99; int s = scene(), m = play_mode();
  if (s != ls || m != lm) { static int n; if (DS_VERBOSE && n++ < 300) dslog("game state: scene %d, play mode %d, touch layout %d", s, m, pad_layout()); ls = s; lm = m; }
}

// ---- hooks ----
extern uintptr_t g_hook_area; static uint32_t g_tr_input, g_tr_core;   // trampolines (Thumb addresses)
uint64_t g_core_us;
void pad_input_c(void) {
  g_play_tick = g_frame;
  icons_set(g_physical);
  ((void (*)(void))g_tr_input)();
  uint32_t ram = *(volatile uint32_t *)G(A_RAM68K); if (!ram) return;
  volatile uint8_t *port = (volatile uint8_t *)(uintptr_t)(ram + 0xc08001);
  if (g_physical) {
    uint8_t v = *port | P_SHOT_A | P_SHOT_C;        // the iOS automatic fire is replaced by the Vita's buttons
    if (g_buttons_now & ov_btn(0)) v &= ~P_SHOT_A;
    else if (g_buttons_now & ov_btn(2)) v &= ~P_SHOT_C;
    else if (g_autoshot) v &= *(volatile uint8_t *)G(A_LASER_TOGGLE) ? ~P_SHOT_A : ~P_SHOT_C;
    if (g_buttons_now & ov_btn(1)) v &= ~P_BOMB;
    *port = v;
  }
  if (g_dirx || g_diry) {
    int mx, my; ship_step(ram, g_dirx, g_diry, &mx, &my);
    G32(A_MOVE_X) = mx; G32(A_MOVE_Y) = my;
    static int lg; if (lg++ < 3) dslogv("controls: physical movement %d,%d (1/64 px)", mx, my);
  }
  if (g_pause_req) {   // START: what the game does when its PAUSE button is touched (0x1197c: 0x18424(0))
    g_pause_req = 0; icons_set(0);
    if (play_mode() == 0) ((void (*)(int))(G(0x18424) | 1))(0);
  }
}
// SCREEN SIZE is LARGE while the gameplay zoom is on (the arcade picture fills the 408 pixels). Only during -drawGame (game.c):
// the game copies game+0x1027e10 (0, 1, 2) into its save data, so the player's own choice is back as soon as the frame is drawn.
int pad_screen_size(int restore, int own) {
  extern int gfx_zoomed(void);
  if (restore) { if (own >= 0) G32(0x1027e10) = own; return -1; }
  if (!gfx_zoomed()) return -1;
  own = G32(0x1027e10); G32(0x1027e10) = 2; return own;
}
// ---- test aids (options.txt, test builds only) and the report of each stage ----
extern int ov_test_lives(void), ov_test_invincible(void), ov_test_stage(int *, int *);
#define RAM_LIVES 0x19854u     // big-endian word: ships in stock (-1 = game over)
#define RAM_INVUL 0x2a908u     // byte: frames of invulnerability left (after a new ship appears)
#define RAM_PLAYER 0x2a8cau    // byte: bit 7 = the ship is in play
static uint32_t g_tr_init; static int g_practice_clear;
static struct { int on, stage, loop, deaths, late, holds; int16_t lives; uint32_t n, spr; uint64_t t0, core, draw, core_max, draw_max; uint32_t h[5]; } R;
static int g_held;
static int be16(uint32_t a) { volatile uint8_t *p = (volatile uint8_t *)(uintptr_t)a; return (int16_t)(p[0] << 8 | p[1]); }
void pad_init_c(void) {        // game+0xb874: the arcade board is switched on (a new game)
  int lo, st; g_practice_clear = 0; { extern void records_run_start(void); records_run_start(); }
  if (ov_test_stage(&lo, &st)) {   // the game's own Practice variables; cleared later, so that the game goes on after the stage
    *(volatile uint16_t *)G(0x1296f3c) = 1; *(volatile uint16_t *)(uintptr_t)*(volatile uint32_t *)G(0xee6278) = st;
    *(volatile uint16_t *)G(0x1296ee2) = lo; *(volatile uint16_t *)(uintptr_t)*(volatile uint32_t *)G(0xee62a0) = lo;
    g_practice_clear = 1; dslog("test: the game starts at %d-%d", lo + 1, st + 1);
  }
  ((void (*)(void))g_tr_init)();
}
static void run_report(const char *why) {
  if (R.on && R.n > 60) {
    double sec = (sceKernelGetProcessTimeWide() - R.t0) / 1e6;
    dslog("[CPU-bound: one core, main thread] STAGE REPORT %d-%d (%s): %.1f s, %u frames, %d held by WAIT CONTROL (%.1f%%), ships lost %d | 68000 %.2f ms avg, %.2f max; drawing %.2f avg, %.2f max; sprites max %u"
          " | frames by work: <8 ms %u, 8-12 %u, 12-15 %u, 15-16.7 %u, over %u", R.loop + 1, R.stage + 1, why, sec, (unsigned)R.n, R.holds, 100.0 * R.holds / R.n, R.deaths,
          R.core / 1000.0 / R.n, R.core_max / 1000.0, R.draw / 1000.0 / R.n, R.draw_max / 1000.0, (unsigned)R.spr, (unsigned)R.h[0], (unsigned)R.h[1], (unsigned)R.h[2], (unsigned)R.h[3], (unsigned)R.h[4]);
  }
  R.on = 0;
}
void pad_run_frame(uint32_t core, uint32_t draw, uint32_t spr) {   // game.c, after every gameplay frame
  if (PORT_RELEASE) return;
  uint32_t ram = *(volatile uint32_t *)G(A_RAM68K); if (!ram) { run_report("end"); return; }
  static int32_t f[16]; ((int (*)(int32_t *))(G(0xbe34) | 1))(f);     // the game's own reader: score, -, hits, stage, loop...
  int inplay = *(volatile uint8_t *)(uintptr_t)(ram + RAM_PLAYER) >> 7, lives = be16(ram + RAM_LIVES);
  if (!R.on || f[3] != R.stage || f[4] != R.loop) {
    run_report("next"); if (!inplay) return;
    memset(&R, 0, sizeof R); R.on = 1; R.stage = f[3]; R.loop = f[4]; R.lives = lives; R.t0 = sceKernelGetProcessTimeWide();
    dslog("run: stage %d-%d starts, score %d, ships in stock %d", R.loop + 1, R.stage + 1, (int)f[0], lives);
  }
  if (lives < R.lives) { R.deaths++; dslog("run: ship lost at %d-%d, %.1f s, score %d", R.loop + 1, R.stage + 1, (sceKernelGetProcessTimeWide() - R.t0) / 1e6, (int)f[0]); }
  R.lives = lives; R.holds += g_held;
  uint32_t w = core + draw; R.n++; R.core += core; R.draw += draw; if (core > R.core_max) R.core_max = core; if (draw > R.draw_max) R.draw_max = draw;
  if (spr > R.spr) R.spr = spr; R.h[w < 8000 ? 0 : w < 12000 ? 1 : w < 15000 ? 2 : w < 16700 ? 3 : 4]++;
}
uint32_t pad_core_c(void) {
  uint32_t ram = *(volatile uint32_t *)G(A_RAM68K);
  if (ram && (*(volatile uint8_t *)(uintptr_t)(ram + RAM_PLAYER) & 0x80)) {
    if (g_practice_clear) { g_practice_clear = 0; *(volatile uint16_t *)G(0x1296f3c) = 0; }
    volatile uint8_t *lv = (volatile uint8_t *)(uintptr_t)(ram + RAM_LIVES);
    if (ov_test_lives() && be16(ram + RAM_LIVES) < 2) { lv[0] = 0; lv[1] = 2; }
    if (ov_test_invincible()) *(volatile uint8_t *)(uintptr_t)(ram + RAM_INVUL) = 200;
  }
  uint64_t t0 = sceKernelGetProcessTimeWide();
  uint32_t r = ((uint32_t (*)(void))g_tr_core)();
  g_core_us += sceKernelGetProcessTimeWide() - t0;
  // WAIT CONTROL: the program sets this byte to 1 when the next frame is held (game+0xc0b8 reads the same one)
  g_held = ram && *(volatile uint8_t *)(uintptr_t)(ram + *(volatile uint32_t *)(uintptr_t)*(volatile uint32_t *)G(0xee614c) + 0x9fc56) == 1;
  return r;
}
// The 68000 program asks 0xc3e0 whether to hold a frame (WAIT CONTROL): counted, not changed.
static uint32_t g_tr_wait, g_wait_yes;
uint32_t pad_wait_c(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
  uint32_t r = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))g_tr_wait)(a, b, c, d);
  if (r) g_wait_yes++;
  return r;
}
uint32_t pad_wait_take(void) { uint32_t n = g_wait_yes; g_wait_yes = 0; return n; }

#define THUNK(name, fn) \
  ".global " name "\n .type " name ", %function\n " name ":\n  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n" \
  "  ldr r12, =" fn "\n  blx r12\n  mov sp, r4\n  pop {r4, pc}\n .ltorg\n"
__asm__(".arm\n .align 2\n" THUNK("pad_th_input", "pad_input_c") THUNK("pad_th_core", "pad_core_c") THUNK("pad_th_wait", "pad_wait_c") THUNK("pad_th_init", "pad_init_c") ".thumb\n");
void pad_th_input(void), pad_th_core(void), pad_th_wait(void), pad_th_init(void);

// Replaces the first 8 bytes of a game function (position-independent instructions, checked) with a jump to target.
// Returns the trampoline that runs the original: those 8 bytes and a jump to the 9th.
uint32_t hook8(uint32_t vm, const uint8_t *expect, void *target, int slot) {
  uint8_t *p = (uint8_t *)G(vm), *t = (uint8_t *)(g_hook_area + slot * 16);
  static const uint8_t ldrpc[4] = {0xdf, 0xf8, 0x00, 0xf0};   // ldr.w pc, [pc, #0]
  if ((vm & 3) || memcmp(p, expect, 8)) { dslog("[warning] controls: unexpected code at game+%#x, hook not installed", (unsigned)vm); return 0; }
  memcpy(t, p, 8); memcpy(t + 8, ldrpc, 4); uint32_t back = (uint32_t)G(vm + 8) | 1; memcpy(t + 12, &back, 4);
  memcpy(p, ldrpc, 4); uint32_t to = (uint32_t)(uintptr_t)target; memcpy(p + 4, &to, 4);
  return (uint32_t)(uintptr_t)t | 1;
}
void pad_patch_code(void) {   // loader.c, before the caches are flushed
  static const uint8_t o0[8] = {0xf0, 0xb5, 0x03, 0xaf, 0x2d, 0xe9, 0x00, 0x0d};
  g_tr_input = hook8(0x118c4, o0, pad_th_input, 0);
  static const uint8_t o1[8] = {0xf0, 0xb5, 0x03, 0xaf, 0x4d, 0xf8, 0x04, 0x8d};
  g_tr_core = hook8(0xbb88, o1, pad_th_core, 1);
  static const uint8_t o2[8] = {0x90, 0xb5, 0x49, 0xf6, 0x7c, 0x50, 0x01, 0xaf};
  g_tr_wait = hook8(0xc3e0, o2, pad_th_wait, 2);
  static const uint8_t o3[8] = {0xf0, 0xb5, 0x4a, 0xf2, 0xe2, 0x70, 0x00, 0x21};
  g_tr_init = hook8(0xb874, o3, pad_th_init, 3);
  { extern void records_patch_code(void); records_patch_code(); }
  if (!g_tr_init) dslog("[warning] test: test_stage is not available");
  dslog("controls: input hook %s, core timing %s, wait counter %s", g_tr_input ? "ready" : "NOT INSTALLED", g_tr_core ? "ready" : "NOT INSTALLED", g_tr_wait ? "ready" : "NOT INSTALLED");
}
