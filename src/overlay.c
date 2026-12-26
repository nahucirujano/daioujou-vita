// Options menu (port menu): opened by pressing and releasing SELECT alone. Styled after the "Controller (1P)"
// screen of the Xbox 360 Mushihimesama Futari (black panel, thin gold frame, white text, yellow selection, button
// icons in a column on the right, Default Setting / EXIT apart at the bottom).
// The panel is drawn on the CPU into an RGBA image (only when something changes) and shown by gl.c, upright in
// YOKO and in TATE. Settings are kept in ux0:data/futari/options.txt (controls.txt up to 1.0).
// Futari: the game's own buttons only (user, stage 4): Shot (A, hold = Focused Shot), Bomb (B), Rapid Shot (C),
// Shot Change (the touch icon bit 0x80) and the port's Auto Shot on/off.
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include "ds.h"
#include "font.h"
#include <psp2/rtc.h>
#include <time.h>

// Panel size: the Options menu is 440 x 400; the Highscores screen 900 x 516 (gl.c scales it down in TATE).
#define MENU_W 440
#define MENU_H 400
#define HS_W 900
#define HS_H 516
static int g_pw = MENU_W, g_ph = MENU_H;
#define PW g_pw
#define PH g_ph
void ov_size(int *w, int *h) { *w = PW; *h = PH; }
// UNLOCK ALL (mushi.c answers the game's unlock questions while it is ON; save.dat is never changed)
static int g_unlock, g_unlock_start;   // (value when the game started: the game's menus read it once; user, build 2h)
int ov_unlock_all(void) { return g_unlock; }

enum { A_SHOT, A_BOMB, A_RAPID, A_AUTO, A_CHANGE, NACT };
static const uint32_t g_def_btn[NACT] = {SCE_CTRL_CROSS, SCE_CTRL_CIRCLE, SCE_CTRL_SQUARE, SCE_CTRL_TRIANGLE, SCE_CTRL_RTRIGGER};
static uint32_t g_btn[NACT];
// FRAME DELAY, named like the Xbox 360 version's option (applied at the next start, gl.c):
//   0 = 1V (Fast): 2 display buffers, the answer to the controls is shown 1 frame later;
//   1 = 2V (PCB): 3 buffers, at most 1 finished frame waiting for the display (2 frames, like the arcade board);
//   2 = 3V (Slow): 3 buffers with no limit (vitaGL's default, 3 frames).
// DoDonPachi (3a, user): the option belongs to the Xbox 360 Futari, so it is not in the menu: always 2V. Tests only: a line
// test_frame_delay=1v|2v|3v in options.txt.
static int g_fast = 1; static char g_tfd[8];
static int g_speed;   // GAME SPEED: 0 = 60 (iPhone, from the factory: user), 1 = 59.17 (PCB)
int ov_game_speed(void) { return g_speed; }
// MUSIC (4a): 0 iPhone, 1 Stereo, 2 Arrange (music360.c). A soundtrack that is not on the memory card is not offered; the
// choice saved in options.txt is kept for when it is.
static int g_music; static const char *const g_mus_name[3] = {"iphone", "stereo", "arrange"}, *const g_mus_label[3] = {"IPHONE", "STEREO (X360)", "ARRANGE (X360)"};
extern int m360_have(int set);
int ov_music(void) { return m360_have(g_music) ? g_music : 0; }
static const char *const g_fd_name[3] = {"1v", "2v", "3v"}, *const g_fd_label[3] = {"1V (FAST)", "2V (PCB)", "3V (SLOW)"};
int ov_frame_delay(void) { return g_fast; }
const char *ov_frame_delay_name(void) { return g_fd_label[g_fast]; }
static int g_fast_applied = -1;   // value used when the display started (gl.c)
void ov_mark_applied(void) { g_fast_applied = g_fast; }
static const uint32_t ASSIGNABLE = SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_SQUARE | SCE_CTRL_TRIANGLE | SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER;
#define CFG GAME_DIR "/options.txt"
#define CFG_OLD GAME_DIR "/controls.txt"   // up to 1.0 (renamed with the menu in 1.01)

uint32_t ov_btn(int a) { return a >= 0 && a < NACT ? g_btn[a] : 0; }

static const struct { const char *name; uint32_t b; } g_names[] = {
  {"CROSS", SCE_CTRL_CROSS}, {"CIRCLE", SCE_CTRL_CIRCLE}, {"SQUARE", SCE_CTRL_SQUARE}, {"TRIANGLE", SCE_CTRL_TRIANGLE},
  {"L", SCE_CTRL_LTRIGGER}, {"R", SCE_CTRL_RTRIGGER}, {"NONE", 0}};
static const char *g_keys[NACT] = {"shot", "bomb", "rapid_shot", "auto_shot", "shot_change"};
static const char *bname(uint32_t b) { for (unsigned i = 0; i < sizeof g_names / sizeof g_names[0]; i++) if (g_names[i].b == b) return g_names[i].name; return "NONE"; }
static void defaults(void) { memcpy(g_btn, g_def_btn, sizeof g_btn); g_speed = 0; g_music = 0; }
// Test builds: "test_infinite_lives=on" in options.txt (not in the menu; written back as it was read). Futari also had
// stage5 / 5boss1 / 5boss2 (infinite until that point): for Black Label they come once those points are found.
static char g_tl[16]; int ov_test_lives(void);
// 0 off, 1 on (always), 2 stage5, 3 s5boss1, 4 s5boss2: infinite lives until that point of the game, normal after it
// test_invincible=on: the ship is never hit. test_stage=1-1 .. 2-5: a new game starts at that loop and stage (then goes on as usual).
static char g_tinv[8]; static int g_tloop, g_tstage;
int ov_test_invincible(void) { return !PORT_RELEASE && !strcmp(g_tinv, "on"); }
int ov_test_stage(int *loop, int *stage) {   // 0-based
  if (PORT_RELEASE || g_tloop < 1 || g_tloop > 2 || g_tstage < 1 || g_tstage > 5) return 0;
  *loop = g_tloop - 1; *stage = g_tstage - 1; return 1;
}
int ov_test_any(void) { int a, b; return ov_test_lives() || ov_test_invincible() || ov_test_stage(&a, &b); }   // -> separate save folder
static int g_spd_n, g_spd_l;   // test_speed=<normal>,<laser> fixed ship speeds, same units as the arcade (22 = TYPE-A; tests only)
int ov_test_speed(int *n, int *l) { if (PORT_RELEASE || g_spd_n <= 0 || g_spd_l <= 0) return 0; *n = g_spd_n; *l = g_spd_l; return 1; }
static char g_tcc[8];   // test_save_custom_clear (stage 6b, tests only)
int ov_test_custom_clear(void) { return !PORT_RELEASE && !strcmp(g_tcc, "on"); }
// build 7b-7d: options.txt test_fast_list / test_fast_draw / test_fast_sort = off turned the new native paths off (to
// compare). Release 1.0 (user, 17-12): the switches are gone, the three paths are always on.
int ov_test_flag(const char *name) { (void)name; return 1; }
int ov_test_lives(void) { if (PORT_RELEASE) return 0; return !strcmp(g_tl, "on") ? 1 : !strcmp(g_tl, "stage5") ? 2 : !strcmp(g_tl, "s5boss1") ? 3 : !strcmp(g_tl, "s5boss2") ? 4 : 0; }
int ov_test_retina(void) { return 0; }   // (Retina test of build 2g: removed in 2h, the user's decision: no mosaic fix, ~49 FPS)
// TATE: the Vita's own left stick and d-pad are turned with the screen (Futari 1.02). SELECT + triangle switches it off
// for Bluetooth plugins that merge the controller into the Vita's own buttons (port 0). tate_controls=rotated|upright
static int g_tate_rot = 1;
static const int g_art = 1;   // 6b: the user chose the square pictures (Overlay Reco/Palm 2.jpg); "full" removed
int ov_tate_rotate(void) { return g_tate_rot; }
static void cfg_save(void);
void ov_set_tate_rotate(int v) { g_tate_rot = v ? 1 : 0; cfg_save(); }
static void cfg_save(void) {
  SceUID fd = sceIoOpen(CFG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); if (fd < 0) return;
  char o[1024]; int n = 0;
  for (int a = 0; a < NACT; a++) n += snprintf(o + n, sizeof o - n, "%s=%s\n", g_keys[a], bname(g_btn[a]));
  n += snprintf(o + n, sizeof o - n, "game_speed=%s\n", g_speed ? "59.17" : "60");
  n += snprintf(o + n, sizeof o - n, "music=%s\n", g_mus_name[g_music]);
  if (g_tfd[0]) n += snprintf(o + n, sizeof o - n, "test_frame_delay=%s\n", g_tfd);
  n += snprintf(o + n, sizeof o - n, "unlock_all=%s\n", g_unlock ? "on" : "off");
  if (g_tl[0]) n += snprintf(o + n, sizeof o - n, "test_infinite_lives=%s\n", g_tl);
  if (g_tinv[0]) n += snprintf(o + n, sizeof o - n, "test_invincible=%s\n", g_tinv);
  if (g_tloop > 0) n += snprintf(o + n, sizeof o - n, "test_stage=%d-%d\n", g_tloop, g_tstage);
  if (g_tcc[0]) n += snprintf(o + n, sizeof o - n, "test_save_custom_clear=%s\n", g_tcc);
  if (g_spd_n > 0) n += snprintf(o + n, sizeof o - n, "test_speed=%d,%d\n", g_spd_n, g_spd_l);
  n += snprintf(o + n, sizeof o - n, "tate_controls=%s\n", g_tate_rot ? "rotated" : "upright");
  sceIoWrite(fd, o, n); sceIoClose(fd);
}
void ov_init(void) {
  static int done; if (done) return; done = 1;   // files_init needs the test options (save folder) before input_init
  defaults();
  char b[1024] = {0}; SceUID fd = sceIoOpen(CFG, SCE_O_RDONLY, 0); int migrated = 0;
  if (fd < 0 && (fd = sceIoOpen(CFG_OLD, SCE_O_RDONLY, 0)) >= 0) migrated = 1;   // settings of 1.0 are kept
  if (fd >= 0) {
    sceIoRead(fd, b, sizeof b - 1); sceIoClose(fd);
    for (char *l = b; l && *l; ) {
      char k[32], v[32];
      if (sscanf(l, " %31[^=]=%31s", k, v) == 2) {
        if (!strcmp(k, "game_speed")) g_speed = !strncmp(v, "59", 2);
        if (!strcmp(k, "music")) for (int i = 0; i < 3; i++) if (!strcmp(v, g_mus_name[i])) g_music = i;
        if (!strcmp(k, "test_frame_delay")) {   // (the frame_delay line of builds 1a-2a is ignored)
          snprintf(g_tfd, sizeof g_tfd, "%s", v);
          if (!PORT_RELEASE) g_fast = !strcmp(v, "1v") ? 0 : !strcmp(v, "3v") ? 2 : 1; }
        if (!strcmp(k, "unlock_all")) g_unlock = !strcmp(v, "on");
        if (!strcmp(k, "test_infinite_lives")) snprintf(g_tl, sizeof g_tl, "%s", v);
        if (!strcmp(k, "test_save_custom_clear")) snprintf(g_tcc, sizeof g_tcc, "%s", v);
        if (!strcmp(k, "test_invincible")) snprintf(g_tinv, sizeof g_tinv, "%s", v);
        if (!strcmp(k, "test_stage")) sscanf(v, "%d-%d", &g_tloop, &g_tstage);
        if (!strcmp(k, "test_speed")) sscanf(v, "%d,%d", &g_spd_n, &g_spd_l);
        if (!strcmp(k, "tate_controls")) g_tate_rot = strcmp(v, "upright") != 0;
        for (int a = 0; a < NACT; a++) if (!strcmp(k, g_keys[a]))
          for (unsigned i = 0; i < sizeof g_names / sizeof g_names[0]; i++) if (!strcmp(v, g_names[i].name)) g_btn[a] = g_names[i].b;
      }
      l = strchr(l, '\n'); if (l) l++;
    }
  }
  g_unlock_start = g_unlock;
  if (g_tl[0]) dslog("test: infinite lives %s (options.txt test_infinite_lives=%s)", (const char *[]){"OFF", "ON", "until Stage 5", "until S5 Boss1", "until S5 Boss2 (True Last Boss)"}[ov_test_lives()], g_tl);
  if (ov_test_any()) dslog("test: infinite lives %s, invincible %s, start at %d-%d; saves go to Documents_test (the real save.dat is not touched)", ov_test_lives() ? "on" : "off", ov_test_invincible() ? "on" : "off", g_tloop, g_tstage);
  if (g_tcc[0]) dslog("test: cleared games with custom options are %s (options.txt test_save_custom_clear=%s)", ov_test_custom_clear() ? "saved too" : "not saved (as the game)", g_tcc);
  if (migrated) { cfg_save(); sceIoRemove(CFG_OLD); dslog("options: controls.txt of 1.0 moved to options.txt"); }
  if (g_spd_n > 0) dslog("test: ship speed %d,%d (1/64 px per frame)", g_spd_n, g_spd_l);
  dslog("controls: shot %s, bomb %s, rapid shot %s, auto shot %s, shot change %s, frame delay %s, game speed %s, music %s, unlock all %s - SELECT opens the Options menu",
        bname(g_btn[0]), bname(g_btn[1]), bname(g_btn[2]), bname(g_btn[3]), bname(g_btn[4]), g_fd_label[g_fast], g_speed ? "59.17 (PCB)" : "60 (iPhone)", g_mus_label[g_music], g_unlock ? "ON" : "OFF");
}

// ---- state ----
static int g_open, g_sel, g_wait, g_dirty = 1, g_changed;
enum { R_SHOT, R_BOMB, R_RAPID, R_AUTO, R_CHANGE, R_MUSIC, R_SPEED, R_UNLOCK, R_DEF, R_BACK, NROW };
// Highscores screen: g_hs 0 closed, 1 table, 2 reset question; page = difficulty g_hd (0-3) and mode g_hm (0-2)
static int g_hs, g_hd, g_hm, g_hq;
static void hs_page(int *d, int *m) { *d = 1; *m = 0; }
static void hs_reset(int d) { (void)d; }
static int hs_get(int d, int m, int t, uint64_t *sc, char *st, int n, int *c, double *dt) { return 0; }
static void hs_open(void) {
  hs_page(&g_hd, &g_hm);
  g_hs = 1; g_hq = 2; PW = HS_W; PH = HS_H; g_dirty = 1;
}
static void hs_close(void) { g_hs = 0; PW = MENU_W; PH = MENU_H; g_dirty = 1; dslog("highscores: closed"); }
int ov_is_open(void) { return g_open; }
void ov_open(void) { if (!g_open) { g_open = 1; g_sel = 0; g_wait = 0; g_dirty = 1; g_changed = 0; dslog("options menu: open"); } }
static void ov_close(void) { if (g_hs) hs_close(); g_open = 0; g_wait = 0; if (g_changed) cfg_save(); dslog("options menu: closed%s%s", g_changed ? " (saved)" : "", g_unlock != g_unlock_start ? " - unlock all changes after restarting the game" : ""); }
static void assign(int a, uint32_t b) {
  for (int o = 0; o < NACT; o++) if (o != a && g_btn[o] == b) g_btn[o] = g_btn[a];   // swap with the action that had it
  g_btn[a] = b; g_changed = 1;
}
static void music_step(int d) {   // next soundtrack found on the memory card
  int m = ov_music(); do m = (m + d + 3) % 3; while (!m360_have(m));
  if (m != ov_music()) { g_music = m; g_changed = 1; dslog("options: music %s", g_mus_label[m]); }
}
static void activate(int row) {
  if (row <= R_CHANGE) { g_wait = 1; }
  else if (row == R_MUSIC) music_step(1);
  else if (row == R_SPEED) { g_speed = !g_speed; g_changed = 1; dslog("options: game speed %s", g_speed ? "59.17 (PCB)" : "60 (iPhone)"); }
  else if (row == R_UNLOCK) { g_unlock = !g_unlock; g_changed = 1; }
  else if (row == R_DEF) { defaults(); g_changed = 1; }
  else if (row == R_BACK) ov_close();
  g_dirty = 1;
}
// Buttons while the menu is open (raw Vita buttons, not turned in TATE). Returns 1: the input was used here.
int ov_buttons(uint32_t held, uint32_t pressed) {
  if (!g_open) return 0;
  static int rep;
  if (held & SCE_CTRL_SELECT) return 1;   // SELECT combos (screenshot) are not menu input
  if (g_hs == 2) {   // reset question: 0 this difficulty, 1 all difficulties, 2 cancel
    if (pressed & SCE_CTRL_UP) { g_hq = (g_hq + 2) % 3; g_dirty = 1; }
    if (pressed & SCE_CTRL_DOWN) { g_hq = (g_hq + 1) % 3; g_dirty = 1; }
    if (pressed & SCE_CTRL_CROSS) { if (g_hq < 2) hs_reset(g_hq == 0 ? g_hd : -1); g_hs = 1; g_dirty = 1; }
    else if (pressed & SCE_CTRL_CIRCLE) { g_hs = 1; g_dirty = 1; }
    return 1;
  }
  if (g_hs == 1) {
    if (pressed & SCE_CTRL_LTRIGGER) { g_hd = (g_hd + 3) % 4; g_dirty = 1; }
    if (pressed & SCE_CTRL_RTRIGGER) { g_hd = (g_hd + 1) % 4; g_dirty = 1; }
    if (pressed & SCE_CTRL_LEFT) { g_hm = (g_hm + 2) % 3; g_dirty = 1; }
    if (pressed & SCE_CTRL_RIGHT) { g_hm = (g_hm + 1) % 3; g_dirty = 1; }
    if (pressed & SCE_CTRL_TRIANGLE) { g_hs = 2; g_hq = 2; g_dirty = 1; }
    else if (pressed & SCE_CTRL_CIRCLE) hs_close();
    return 1;
  }
  if (g_wait) {
    uint32_t b = pressed & ASSIGNABLE;
    if (b) { b &= -b; assign(g_sel, b); g_wait = 0; g_dirty = 1; }
    return 1;
  }
  uint32_t ud = held & (SCE_CTRL_UP | SCE_CTRL_DOWN);
  int step = 0;
  if (pressed & SCE_CTRL_UP) step = -1; else if (pressed & SCE_CTRL_DOWN) step = 1;
  else if (ud && ++rep > 20 && rep % 5 == 0) step = (held & SCE_CTRL_UP) ? -1 : 1;
  if (!ud) rep = 0;
  if (step) { g_sel = (g_sel + step + NROW) % NROW; g_dirty = 1; }
  if ((pressed & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT)) && g_sel == R_MUSIC) { music_step(pressed & SCE_CTRL_LEFT ? -1 : 1); g_dirty = 1; }
  if ((pressed & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT)) && (g_sel == R_SPEED || g_sel == R_UNLOCK)) activate(g_sel);
  if (pressed & SCE_CTRL_CROSS) activate(g_sel);
  else if (pressed & SCE_CTRL_CIRCLE) { ov_close(); g_dirty = 1; }
  return 1;
}
// Touch on the panel (panel coordinates): a row is selected and used, as with x.
#define ROW_Y0 62
#define ROW_H 28
static int row_y(int r) { return r <= R_UNLOCK ? ROW_Y0 + r * ROW_H : ROW_Y0 + (R_UNLOCK + 1) * ROW_H + 18 + (r - R_DEF) * ROW_H; }
void ov_touch(float px, float py) {
  if (!g_open || g_hs || px < 0 || py < 0 || px >= PW || py >= PH) return;
  for (int r = 0; r < NROW; r++) if (py >= row_y(r) - 4 && py < row_y(r) + ROW_H - 4) {
    if (g_wait) return;
    g_sel = r; activate(r); return;
  }
}

// ---- drawing (CPU, RGBA) ----
static uint8_t *g_px;
static void put(int x, int y, int r, int g, int b, float a) {
  if (x < 0 || y < 0 || x >= PW || y >= PH || a <= 0) return;
  uint8_t *p = g_px + (y * PW + x) * 4; if (a > 1) a = 1;
  p[0] = p[0] + (r - p[0]) * a; p[1] = p[1] + (g - p[1]) * a; p[2] = p[2] + (b - p[2]) * a; p[3] = 255;
}
static float seg_d(float px, float py, float ax, float ay, float bx, float by) {
  float dx = bx - ax, dy = by - ay, t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
  if (t < 0) t = 0; if (t > 1) t = 1; float ex = ax + t * dx - px, ey = ay + t * dy - py; return sqrtf(ex * ex + ey * ey);
}
// PlayStation-style button: dark disc with the coloured symbol (shoulder buttons: grey rounded key with the letter)
static void icon(int cx, int cy, uint32_t b) {
  if (b == SCE_CTRL_LTRIGGER || b == SCE_CTRL_RTRIGGER) {
    for (int y = cy - 11; y <= cy + 11; y++) for (int x = cx - 16; x <= cx + 16; x++) {
      float dx = fabsf(x - cx) - 10, dy = fabsf(y - cy) - 5, d = sqrtf(fmaxf(dx, 0) * fmaxf(dx, 0) + fmaxf(dy, 0) * fmaxf(dy, 0)) - 6;
      put(x, y, 200, 200, 205, 0.5f - d);
    }
    font_draw(g_px, PW, PH, PW * 4, b == SCE_CTRL_LTRIGGER ? "L" : "R", cx - 16, cy - 12, 32, 18, 0x303030FF, 1, 32, 1);
    return;
  }
  int r = 13, cr = 255, cg = 255, cb = 255;
  if (b == SCE_CTRL_CROSS) { cr = 120; cg = 160; cb = 255; } else if (b == SCE_CTRL_CIRCLE) { cr = 255; cg = 95; cb = 95; }
  else if (b == SCE_CTRL_SQUARE) { cr = 235; cg = 130; cb = 210; } else if (b == SCE_CTRL_TRIANGLE) { cr = 60; cg = 220; cb = 175; }
  for (int y = cy - r - 1; y <= cy + r + 1; y++) for (int x = cx - r - 1; x <= cx + r + 1; x++) {
    float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
    put(x, y, 230, 230, 230, r + 0.5f - d);          // light rim
    put(x, y, 35, 35, 40, r - 1.5f - d);             // dark disc
    float s = 1e9f;
    if (b == SCE_CTRL_CROSS) s = fminf(seg_d(x, y, cx - 6, cy - 6, cx + 6, cy + 6), seg_d(x, y, cx - 6, cy + 6, cx + 6, cy - 6));
    else if (b == SCE_CTRL_CIRCLE) s = fabsf(d - 6.5f);
    else if (b == SCE_CTRL_SQUARE) { float ax = fabsf(x - cx), ay = fabsf(y - cy); s = fabsf(fmaxf(ax, ay) - 5.5f); }
    else if (b == SCE_CTRL_TRIANGLE) { float t0x = cx, t0y = cy - 7, t1x = cx - 7, t1y = cy + 5, t2x = cx + 7, t2y = cy + 5;
      s = fminf(seg_d(x, y, t0x, t0y, t1x, t1y), fminf(seg_d(x, y, t1x, t1y, t2x, t2y), seg_d(x, y, t2x, t2y, t0x, t0y))); }
    if (s < 1e8f) put(x, y, cr, cg, cb, 2.0f - s);
  }
}
// spaced capitals, like the original menus
static void text(const char *t, int x, int y, float size, uint32_t rgba, int spacing) {
  char c[2] = {0, 0};
  for (; *t; t++) {
    c[0] = *t; float w, h; font_measure(c, size, 1000, 1, &w, &h);
    if (*t == ' ') w = size * 0.45f;
    font_draw(g_px, PW, PH, PW * 4, c, x + 1, y + 2, 0, size, 0x00000090, 0, 1000, 1);   // shadow
    font_draw(g_px, PW, PH, PW * 4, c, x, y, 0, size, rgba, 0, 1000, 1);
    x += (int)w + spacing;
  }
}
static int text_w(const char *t, float size, int spacing) {   // width of text() output
  char c[2] = {0, 0}; int x = 0;
  for (; *t; t++) { c[0] = *t; float w, h; font_measure(c, size, 1000, 1, &w, &h); if (*t == ' ') w = size * 0.45f; x += (int)w + spacing; }
  return x - spacing;
}
static void frame_panel(void) {
  // black panel with a thin gold double frame and small rounded corners (Xbox 360 Futari menus)
  for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) {
    float cx = fminf(x, PW - 1 - x), cy = fminf(y, PH - 1 - y);
    float e = (cx < 8 && cy < 8) ? 8 - sqrtf((8 - cx) * (8 - cx) + (8 - cy) * (8 - cy)) : fminf(cx, cy);   // distance to the edge
    uint8_t *p = g_px + (y * PW + x) * 4;
    // outside the rounded box: fully transparent (the bezel or the game shows through); the rounded edge is
    // antialiased (coverage from the distance), so no jagged or coloured remains at the corners
    float cov = e + 0.5f; if (cov <= 0) { p[0] = p[1] = p[2] = p[3] = 0; continue; } if (cov > 1) cov = 1;
    if (e < 0) e = 0;
    p[0] = p[1] = p[2] = 6; p[3] = 245;
    float shade = 0.75f + 0.25f * (1 - (float)y / PH);   // gold a bit brighter at the top
    if (e < 3.2f) { float k = e < 1 ? 0.55f : 1.0f; p[0] = 196 * k * shade; p[1] = 160 * k * shade; p[2] = 92 * k * shade; p[3] = 255; }
    else if (e >= 5 && e < 6.2f) { p[0] = 150 * shade; p[1] = 120 * shade; p[2] = 66 * shade; p[3] = 245; }
    p[3] = (uint8_t)(p[3] * cov + 0.5f);
  }
}
static void render_menu(void) {
  uint32_t W = 0xEDEDEDFF, Y = 0xFFE628FF, G = 0x9A9A9AFF;
  text("Options", 26, 20, 17, W, 1);
  static const char *lab[NROW] = {"SHOT / LASER", "BOMB / HYPER", "FULL-AUTO", "AUTO SHOT ON/OFF", "SHOT CHANGE", "MUSIC", "GAME SPEED", "UNLOCK ALL",
                                  "Default Setting", "EXIT"};
  for (int r = 0; r < NROW; r++) {
    int y = row_y(r);
    text(lab[r], 26, y, 17, r == g_sel ? Y : W, 1);
    if (r <= R_CHANGE) {
      int ix = PW - 52;
      if (g_wait && r == g_sel) text("?", ix - 5, y, 17, Y, 0);
      else if (g_btn[r]) icon(ix, y + 10, g_btn[r]);
      else text("-", ix - 4, y, 17, G, 0);
    } else if (r == R_MUSIC || r == R_SPEED || r == R_UNLOCK) {
      const char *v = r == R_MUSIC ? g_mus_label[ov_music()] : r == R_UNLOCK ? (g_unlock ? "ON" : "OFF") : g_speed ? "59.17 (PCB)" : "60 (iPhone)";
      text(v, PW - 36 - text_w(v, 17, 1), y, 17, r == g_sel ? Y : W, 1);
    }
  }
  const char *help = g_wait ? "Press the button for this action" : g_sel <= R_CHANGE ? "X: change   O: back" :
                     g_sel == R_MUSIC && !m360_have(1) && !m360_have(2) ? "X360 music: see the README" :
                     g_sel == R_MUSIC || g_sel == R_SPEED ? "X: change   O: back" : g_sel == R_UNLOCK ? (g_unlock != g_unlock_start ? "Restart the game to apply" : "X: change   O: back") : "X: OK   O: back";
  text(help, 26, PH - 34, 14, G, 1);
}

// ---- Highscores screen (UNLOCK-ALL-y-pantalla-records.md: design approved by the user, build 2g) ----
// One page per difficulty (L/R) and mode (Left/Right); Futari had four rows: Reco Normal, Reco Abnormal, Palm Normal,
// Palm Abnormal, with the user's icons (app0:bezels/icon_*.png, 96x96, shown at 80x80), score, stage, continues
// and date (year/month/day, as the Xbox 360 replay list). All text white, as the user asked.
// Black Label (stage 6): two rows, Reco and Palm, with the user's art (Overlay Reco/Palm 2.jpg, 160x160), scaled when
// the VPK is built (app0:bezels/hs_*_square.png) and shown as they are. (6a also had the tall "full" pictures and the
// option HIGHSCORES ART to choose; the user chose the square ones, 6b keeps only those.)
typedef struct { uint8_t *px; int w, h; } Art;
static Art g_artimg[2][2]; static int g_art_tried;
static void load_icons(void) {
  if (g_art_tried) return; g_art_tried = 1;
  extern unsigned char *stbi_load_from_memory(const unsigned char *b, int len, int *x, int *y, int *comp, int req);
  static const char *const name[2][2] = {{"", ""}, {"hs_reco_square", "hs_palm_square"}};
  int ok = 0;
  for (int a = 1; a < 2; a++) for (int k = 0; k < 2; k++) {
    char path[96]; snprintf(path, sizeof path, "app0:bezels/%s.png", name[a][k]);
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0); if (fd < 0) { dslog("[warning] highscores: %s not found", path); continue; }
    int n = sceIoLseek(fd, 0, SCE_SEEK_END); sceIoLseek(fd, 0, SCE_SEEK_SET);
    unsigned char *buf = malloc(n); sceIoRead(fd, buf, n); sceIoClose(fd);
    int w, h, ch; unsigned char *src = stbi_load_from_memory(buf, n, &w, &h, &ch, 4); free(buf);
    if (!src) { dslog("[warning] highscores: %s not readable", path); continue; }
    g_artimg[a][k].px = src; g_artimg[a][k].w = w; g_artimg[a][k].h = h; ok++;
  }
  dslog("highscores: art %s (%d of 2 pictures)", ok == 2 ? "loaded" : "missing (see warnings)", ok);
}
static void blit_art(const Art *ar, int ox, int oy) {
  for (int y = 0; y < ar->h; y++) for (int x = 0; x < ar->w; x++) {
    const uint8_t *q = ar->px + (y * ar->w + x) * 4;
    int px = ox + x, py = oy + y; if (px < 0 || py < 0 || px >= PW || py >= PH) continue;
    uint8_t *p = g_px + (py * PW + px) * 4; p[0] = q[0]; p[1] = q[1]; p[2] = q[2]; p[3] = 255;
  }
}
// filled rounded rectangle (antialiased edge), blended over the panel
static void rrect(int x0, int y0, int x1, int y1, float rad, int r, int g, int b, float alpha) {
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
    float cx = fminf(x - x0, x1 - 1 - x), cy = fminf(y - y0, y1 - 1 - y);
    float e = (cx < rad && cy < rad) ? rad - sqrtf((rad - cx) * (rad - cx) + (rad - cy) * (rad - cy)) : fminf(cx, cy);
    float cov = e + 0.5f; if (cov <= 0) continue; if (cov > 1) cov = 1;
    put(x, y, r, g, b, cov * alpha);
  }
}
static void hline(int x0, int x1, int y, int r, int g, int b) { for (int x = x0; x < x1; x++) put(x, y, r, g, b, 1); }
// text whose line box is centred on cy; align 0 left of x, 1 centred on x, 2 right of x
static void text_at(const char *t, int x, int cy, float size, uint32_t rgba, int align) {
  int w = text_w(t, size, 1), y = cy - (int)(font_line_height(size) / 2);
  text(t, align == 1 ? x - w / 2 : align == 2 ? x - w : x, y, size, rgba, 1);
}
static void fmt_score(uint64_t v, char *b) {
  char t[32]; int n = snprintf(t, sizeof t, "%llu", (unsigned long long)v), o = 0;
  for (int i = 0; i < n; i++) { b[o++] = t[i]; if ((n - 1 - i) % 3 == 0 && i < n - 1) b[o++] = ','; }
  b[o] = 0;
}
static void fmt_date(double d, char *b, int n) {
  // seconds since 2001-01-01 UTC (as the game stores dates) -> local date and time of the Vita
  SceDateTime dt; SceRtcTick u, l;
  sceRtcSetTime_t(&dt, (time_t)(d + 978307200.0)); sceRtcGetTick(&dt, &u);
  if (sceRtcConvertUtcToLocalTime(&u, &l) >= 0) sceRtcSetTick(&dt, &l);
  snprintf(b, n, "%02d/%02d/%02d %02d:%02d", dt.year % 100, dt.month, dt.day, dt.hour, dt.minute);
}
// a row of tabs, right-aligned at x_right, centred on cy; the current one filled (gold, or the mode's colour)
static int tabs(const char *const *items, int n, int cur, int x_right, int cy, const uint8_t (*col)[3]) {
  int x = x_right;
  for (int i = n - 1; i >= 0; i--) {
    int w = text_w(items[i], 15, 1) + 20; x -= w;
    if (i == cur) {
      if (col) rrect(x, cy - 12, x + w, cy + 12, 5, col[i][0], col[i][1], col[i][2], 1);
      else rrect(x, cy - 12, x + w, cy + 12, 5, 196, 160, 92, 1);
      int bright = col && col[i][0] + col[i][1] + col[i][2] > 450;   // (God: yellow, dark text as the difficulty tabs)
      text_at(items[i], x + w / 2, cy, 15, col && !bright ? 0xFFFFFFFF : 0x141414FF, 1);
    } else text_at(items[i], x + w / 2, cy, 15, 0x9A9A9AFF, 1);
    x -= 6;
  }
  return x;   // left end of the row
}
static void render_hs(void) {
  load_icons();
  uint32_t W = 0xEDEDEDFF, G = 0x9A9A9AFF;
  text("HIGHSCORES  -  ALL STAGES", 24, 16, 19, W, 1);
  static const char *const dn[4] = {"NOVICE", "NORMAL", "HARD", "HELL"}, *const mn[3] = {"Original", "Maniac", "God"};
  static const uint8_t mc[3][3] = {{40, 150, 60}, {160, 30, 30}, {250, 210, 20}};   // God: yellow (user, 16-12)
  int lx = tabs(dn, 4, g_hd, PW - 36, 26, NULL);
  text_at("L", lx - 10, 26, 14, G, 1); text_at("R", PW - 20, 26, 14, G, 1);
  lx = tabs(mn, 3, g_hm, PW - 36, 62, mc);
  text_at("<", lx - 10, 62, 14, G, 1); text_at(">", PW - 20, 62, 14, G, 1);
  hline(20, PW - 20, 82, 150, 120, 66);
  // (no CONTINUE column since 2h: the game's record keeps which credit made the score, not the continues used;
  //  user, build 2g)
  text_at("SCORE", 430, 99, 13, G, 2); text_at("STAGE", 480, 99, 13, G, 0); text_at("DATE", 670, 99, 13, G, 0);
  for (int k = 0; k < 2; k++) {   // Reco, Palm
    int ry = 112 + k * 182, cy = ry + 87;
    rrect(20, ry, PW - 20, ry + 174, 6, 24, 24, 24, 0.96f);
    const Art *ar = &g_artimg[g_art][k];
    if (ar->px) blit_art(ar, 50 + (160 - ar->w) / 2, ry + 7);
    uint64_t sc; char st[24], b[40]; int cont; double date;
    if (hs_get(g_hd, g_hm, k, &sc, st, sizeof st, &cont, &date)) {
      fmt_score(sc, b); text_at(b, 430, cy, 30, W, 2);
      text_at(st, 480, cy, 22, W, 0);
      fmt_date(date, b, sizeof b); text_at(b, 670, cy, 20, W, 0);
    } else text_at("---", 430, cy, 30, G, 2);
  }
  text("L/R: Difficulty    Left/Right: Mode    Triangle: Reset    O: Back", 24, PH - 30, 13, G, 1);
  if (g_hs == 2) {   // reset question, in a small framed box in the middle
    int bw = 440, bh = 190, bx = (PW - bw) / 2, by = (PH - bh) / 2;
    rrect(bx, by, bx + bw, by + bh, 8, 196, 160, 92, 1);
    rrect(bx + 3, by + 3, bx + bw - 3, by + bh - 3, 6, 6, 6, 6, 1);
    text_at("Reset highscores?", bx + bw / 2, by + 26, 18, W, 1);
    char o0[48]; snprintf(o0, sizeof o0, "This difficulty (%s)", dn[g_hd]);
    const char *opt[3] = {o0, "All difficulties", "Cancel"};
    for (int i = 0; i < 3; i++) text_at(opt[i], bx + bw / 2, by + 66 + i * 30, 17, i == g_hq ? 0xFFE628FF : W, 1);
    text_at("All Stages and Score Attack records", bx + bw / 2, by + 152, 12, G, 1);
    text_at("X: OK   O: Cancel", bx + bw / 2, by + 172, 12, G, 1);
  }
}
static void render(void) {
  if (!g_px) g_px = malloc(HS_W * HS_H * 4);
  frame_panel();
  if (g_hs) render_hs(); else render_menu();
}
const uint8_t *ov_pixels(int *w, int *h, int *dirty) {
  *dirty = 0;
  if (!g_open) { *w = PW; *h = PH; return NULL; }
  if (g_dirty) { render(); g_dirty = 0; *dirty = 1; }
  *w = PW; *h = PH;
  return g_px;
}
