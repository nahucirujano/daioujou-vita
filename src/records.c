// Records by difficulty (build 3a). The game keeps six records (ship x Element Doll) and does not say with which difficulty
// they were made. The port keeps 4 x 6 in GAME_DIR/Documents/records.dat (Documents_test with the test aids) in the game's own
// format, and answers -[savedata getLocalScore:] with the table of the right difficulty:
//  - OPTIONS > LOCAL SCORE: the difficulty chosen in the main menu; L / R change it; the title says which one it is;
//  - end of a run: the difficulty the run started with.
// Only the first credit counts (user): when a continue is used, the first credit is stored at once and the rest of the run is
// not. save.dat keeps being written by the game as before. The CUSTOM record is the game's own and does not come here.
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include "objc.h"
#include "ds.h"
#define G(a) (g_base + (a) - g_vmbase)
#define G32(a) (*(volatile int32_t *)G(a))
#define A_DIFFICULTY 0x1027e2cu   // 0 NOVICE, 1 NORMAL, 2 HARD, 3 HELL
#define A_RANK_TITLE 0xede365u    // "NORMAL RANKING" (15 bytes)
typedef struct { uint32_t w[9]; } Rec;   // the game's: score i64, hits, stage, loop, all clear, continues, date (double)
_Static_assert(sizeof(Rec) == 36, "record size");
// How far the run got inside the stage (3b, user: the notation of the arcade rankings). The game only stores stage and loop.
enum { M_STAGE, M_BOSS, M_BOSS2, M_CLEAR };
static struct { char magic[4]; uint32_t ver; Rec r[4][6]; uint8_t mark[4][6]; uint32_t sum; } F;   // version 2; version 1 had no marks
static int g_loaded;
static const char *const g_dn[4] = {"NOVICE", "NORMAL", "HARD", "HELL"};
extern int ov_test_any(void), pad_run_active(void); extern volatile uint32_t g_mainloop_count;
static uint64_t score_of(const Rec *r) { return (uint64_t)r->w[1] << 32 | r->w[0]; }
static uint32_t sum_of(void) { uint32_t h = 2166136261u; const uint8_t *p = (const uint8_t *)&F.r; for (unsigned i = 0; i < sizeof F.r + sizeof F.mark; i++) h = (h ^ p[i]) * 16777619u; return h; }
static uint32_t sum_v1(const Rec *r) { uint32_t h = 2166136261u; const uint8_t *p = (const uint8_t *)r; for (unsigned i = 0; i < sizeof F.r; i++) h = (h ^ p[i]) * 16777619u; return h; }
static void label(char *o, size_t n, const Rec *r, int mark) {
  int st = (int)r->w[3] + 1, lp = (int)r->w[4] + 1;
  if (r->w[5] || (mark == M_CLEAR && st == 5)) snprintf(o, n, "%d ALL", r->w[5] ? 2 : lp);
  else if (mark == M_BOSS || mark == M_BOSS2) snprintf(o, n, "S%d-%d BOSS%s", lp, st, lp == 2 && st == 5 ? (mark == M_BOSS2 ? "2" : "1") : "");
  else snprintf(o, n, "STAGE %d-%d", lp, st);
}
static const char *path(void) { return ov_test_any() ? GAME_DIR "/Documents_test/records.dat" : GAME_DIR "/Documents/records.dat"; }
static void load(void) {
  if (g_loaded) return; g_loaded = 1;
  SceUID fd = sceIoOpen(path(), SCE_O_RDONLY, 0); int n = -1;
  if (fd >= 0) { n = sceIoRead(fd, &F, sizeof F); sceIoClose(fd); }
  if (n == 876 && !memcmp(F.magic, "DREC", 4) && F.ver == 1) {   // build 3a: the same table without the marks
    uint32_t s; memcpy(&s, &F.mark, 4);
    if (s == sum_v1(&F.r[0][0])) { memset(&F.mark, 0, sizeof F.mark); F.ver = 2; F.sum = sum_of(); n = sizeof F; dslog("records: records.dat of build 3a, boss marks start empty"); }
  }
  if (n != sizeof F || memcmp(F.magic, "DREC", 4) || F.ver != 2 || F.sum != sum_of()) {
    if (fd >= 0) { char bad[96]; snprintf(bad, sizeof bad, "%s.bad", path()); sceIoRemove(bad); sceIoRename(path(), bad); }
    memset(&F, 0, sizeof F); memcpy(F.magic, "DREC", 4); F.ver = 2;
    dslog("records: %s, the 4 x 6 table starts empty", fd < 0 ? "no records.dat yet" : "[warning] records.dat not valid (kept as records.dat.bad)");
  } else for (int d = 0; d < 4; d++) for (int i = 0; i < 6; i++) if (score_of(&F.r[d][i])) {
    char l[24]; label(l, sizeof l, &F.r[d][i], F.mark[d][i]); dslog("records: %s %d = %llu, %s", g_dn[d], i, (unsigned long long)score_of(&F.r[d][i]), l); }
}
static void store(void) {
  F.sum = sum_of(); char tmp[96]; snprintf(tmp, sizeof tmp, "%s.tmp", path());
  sceIoMkdir(ov_test_any() ? GAME_DIR "/Documents_test" : GAME_DIR "/Documents", 0777);
  SceUID fd = sceIoOpen(tmp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); int n = -1;
  if (fd >= 0) { n = sceIoWrite(fd, &F, sizeof F); sceIoClose(fd); }
  if (n != sizeof F) { dslog("[error] records: could not write %s (%#x)", tmp, fd < 0 ? fd : n); return; }
  sceIoRemove(path()); int r = sceIoRename(tmp, path()); if (r < 0) dslog("[error] records: rename failed (%#x)", r);
}
static int current(void) { int d = G32(A_DIFFICULTY); return d < 0 || d > 3 ? 1 : d; }

// ---- the run ----
static int g_run_d = -1, g_credit_over, g_have; static Rec g_first; static uint32_t g_first_i; static int g_first_m;
// The tune says it: 2 = boss, 8 = boss of 1-5 and first boss of 2-5, 9 = true last boss, 3 = stage clear.
static int g_mark, g_mark_st = -1;
static void mark_frame(int stage, int loop, int allclear) {
  extern int game_bgm_tune(void); int t = game_bgm_tune(), m = g_mark, st = loop * 5 + stage;
  if (st != g_mark_st) { g_mark_st = st; m = M_STAGE; }
  if (m == M_STAGE && (t == 2 || t == 8)) m = M_BOSS;
  if (t == 9 && m < M_BOSS2) m = M_BOSS2;
  if (stage == 4 && t == 3 && ((loop == 0 && m == M_BOSS) || (loop == 1 && m == M_BOSS2))) m = M_CLEAR;
  if (allclear) m = M_CLEAR;
  if (m != g_mark) { g_mark = m; if (m) dslog("records: %d-%d %s (tune %d)", loop + 1, stage + 1, m == M_BOSS ? "boss" : m == M_BOSS2 ? "true last boss" : "loop complete", t); }
}
static void submit(uint32_t i, const Rec *r, int mark, const char *why) {
  load(); int d = g_run_d >= 0 ? g_run_d : current(); Rec *o = &F.r[d][i];
  int better = score_of(r) > score_of(o); char l[24]; label(l, sizeof l, r, mark);
  dslog("records: %s, %s %u: score %llu, hits %d, %s, continues %d (record %llu) -> %s", why, g_dn[d], (unsigned)i, (unsigned long long)score_of(r), (int)r->w[2], l, (int)r->w[6], (unsigned long long)score_of(o), better ? "NEW RECORD" : "kept");
  if (!better) return;
  *o = *r; F.mark[d][i] = (uint8_t)mark; double now = (double)time(NULL) - 978307200.0; memcpy(&o->w[7], &now, 8);
  store();
}
void records_run_start(void) { g_run_d = current(); g_credit_over = g_have = 0; g_mark = 0; g_mark_st = -1; dslog("records: a run starts, difficulty %s", g_dn[g_run_d]); }
void records_run_frame(void) {   // after every frame of play
  if (g_credit_over || g_run_d < 0 || !*(volatile uint32_t *)G(A_RAM68K)) return;
  if (*(volatile uint16_t *)(uintptr_t)*(volatile uint32_t *)G(0xee6170)) return;        // Practice: no records (as the game)
  static int32_t f[16]; ((int (*)(int32_t *))(G(0xbe34) | 1))(f);
  uint32_t i = (uint32_t)(f[9] * 3 + f[10]); mark_frame(f[3], f[4], f[5]);
  if (f[6] <= 0) {
    if (i < 6 && (!g_have || ((uint64_t)(uint32_t)f[1] << 32 | (uint32_t)f[0]) >= score_of(&g_first))) { memcpy(&g_first, f, sizeof g_first); g_first_i = i; g_first_m = g_mark; g_have = 1; }
    return;
  }
  g_credit_over = 1;
  if (!g_have || ((int (*)(void))(G(0x16d94) | 1))() == 1) return;                        // Custom: the game's own CUSTOM record
  submit(g_first_i, &g_first, g_first_m, "continue used, first credit");
}

// ---- OPTIONS > LOCAL SCORE ----
static int g_view, g_titled = -1; static uint32_t g_seen = 0x80000000u, g_full = 0x80000000u; static unsigned g_seq;
static int visible(void) { return g_mainloop_count - g_seen < 3; }
static void title(void) {
  if (g_titled == g_view) return; g_titled = g_view;
  char *t = (char *)G(A_RANK_TITLE); if (memcmp(t + (t[0] == 'H' && t[1] == 'A' ? 5 : t[0] == 'H' ? 5 : 7), "RANKING", 8)) { dslog("[warning] records: ranking title not found"); return; }
  snprintf(t, 15, "%s RANKING", g_dn[g_view]);
}
static void unlock_frame(void);
void records_frame(void) {   // before every frame of the game
  unlock_frame();
  if (!visible() && g_view != current()) g_view = current();
  title();
}
void records_buttons(uint32_t pressed) {
  if (!visible() || pad_run_active() || !(pressed & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER))) return;
  g_view = (g_view + (pressed & SCE_CTRL_RTRIGGER ? 1 : 3)) & 3; dslogv("records: local score shows %s", g_dn[g_view]);
}
static IMP g_get_o, g_set_o;
IMPL static void *rec_get(id s, SEL c, uint32_t i) {
  if (i > 5) return NULL;
  load();
  if (pad_run_active()) return &F.r[g_run_d >= 0 ? g_run_d : current()][i];
  g_seq = i == 0 ? 1 : i == g_seq ? g_seq + 1 : 0;      // the ranking asks for 0 to 5 in a row, every frame
  int v = visible();
  if (g_seq == 6) {   // (3b: two frames in a row; the game also asks once when it starts and when it returns to the menu)
    uint32_t ago = g_mainloop_count - g_full; g_full = g_mainloop_count;
    if (ago == 0 || ago > 2) return &F.r[g_view][i];
    if (!v) { extern void gfx_toast(const char *); gfx_toast("L / R: Difficulty"); dslogv("records: local score opened, %s", g_dn[g_view]); }
    g_seen = g_mainloop_count;
  }
  return &F.r[g_view][i];
}
IMPL static int rec_set(id s, SEL c, uint32_t i, const Rec *r) {
  if (i < 6 && r) { if (g_credit_over || (int)r->w[6] > 0) dslog("records: the run used continues, only its first credit counts"); else submit(i, r, g_mark, "end of the run"); }
  return ((IMPL int (*)(id, SEL, uint32_t, const Rec *))g_set_o)(s, c, i, r);   // save.dat, as always
}
// ---- the rows of LOCAL SCORE (3b, user): "STAGE 1-1", "S1-1 BOSS", "1 ALL", "S2-5 BOSS2" ----
// The game draws "STAGE" as a picture and "1 - 1" as three; both are taken out (records_patch_code) and the text is drawn with
// the game's own 12x24 letters (sprites 0xee42 + character, capitals only) at 3/4 of their size.
static uint32_t g_tr_row, g_tr_flag;
void records_row_c(uint32_t idx, int x, int y, const Rec *r) {
  ((void (*)(uint32_t, int, int, const Rec *))(uintptr_t)g_tr_row)(idx, x, y, r);
  int mark = 0; for (int d = 0; d < 4; d++) if (r >= F.r[d] && r < F.r[d] + 6) mark = F.mark[d][r - F.r[d]];
  char l[24]; label(l, sizeof l, r, mark);
  int cx = x - 74, cy = y - 17 - 10 - 6;   // (3b showed them 6 px too low; measured on the user's screenshot)
  for (const char *c = l; *c; c++) {
    if (*c == ' ') { cx += 5; continue; }
    uint8_t *h = ((uint8_t *(*)(uint32_t, int, int, int))(uintptr_t)(G(0x104e0) | 1))(0xee42 + *c - 32, (int16_t)cx, (int16_t)cy, 1);
    if (h) { float z = 0.75f; memcpy(h + 0x38, &z, 4); memcpy(h + 0x3c, &z, 4); }
    cx += 9;
  }
}

// ---- UNLOCK ALL (Options menu, applied when the game starts): Practice with the 5 + 5 stages, tutorial pages, unlimited
// continues. Only what is earned by playing (user agreed the list); the shop is not touched. save.dat never gets these values.
static int g_ua = -1; static int32_t g_real_cr = -1;
#define A_CREDITS 0x1027e28u   // continues allowed; 10 = no limit
static int ua(void) { extern int ov_unlock_all(void); if (g_ua < 0) { g_ua = ov_unlock_all(); if (g_ua) dslog("unlock all: ON"); } return g_ua; }
uint32_t records_flag_c(uint32_t i, uint32_t lr) {   // game+0x2a140: unlock flag i (0 closed, 1 new, 2 seen)
  uint32_t v = ((uint32_t (*)(uint32_t))(uintptr_t)g_tr_flag)(i);
  if (v || i < 1 || i > 15 || !ua()) return v;
  static const uint32_t menus[] = {0x172a2, 0x21a5e, 0x21b5c, 0x22bc6, 0x22bde, 0x22bec, 0x22bfa, 0x22c4c, 0x2b99e};   // (the code that awards flags gets the truth)
  uint32_t a = (lr & ~1u) - (uint32_t)g_base + (uint32_t)g_vmbase;
  for (unsigned k = 0; k < sizeof menus / 4; k++) if (a == menus[k]) return 2;
  return v;
}
static void unlock_frame(void) {
  if (!ua()) return;
  int32_t v = G32(A_CREDITS); if (v == 10) return;
  g_real_cr = v; G32(A_CREDITS) = 10;
}
static IMP g_cr_o;
IMPL static void cr_set(id s, SEL c, int32_t v) {
  if (ua() && v == 10 && g_real_cr >= 0) v = g_real_cr;
  ((IMPL void (*)(id, SEL, int32_t))g_cr_o)(s, c, v);
}
__asm__(".arm\n .align 2\n"
  ".global records_th_row\n .type records_th_row, %function\nrecords_th_row:\n push {r4, lr}\n mov r4, sp\n bic sp, sp, #7\n ldr r12, =records_row_c\n blx r12\n mov sp, r4\n pop {r4, pc}\n .ltorg\n"
  ".global records_th_flag\n .type records_th_flag, %function\nrecords_th_flag:\n push {r4, lr}\n mov r1, lr\n mov r4, sp\n bic sp, sp, #7\n ldr r12, =records_flag_c\n blx r12\n mov sp, r4\n pop {r4, pc}\n .ltorg\n"
  ".thumb\n");
void records_th_row(void), records_th_flag(void);
void records_patch_code(void) {   // from pad_patch_code: before the caches are flushed
  extern uint32_t hook8(uint32_t vm, const uint8_t *expect, void *target, int slot);
  static const uint8_t o0[8] = {0xf0, 0xb5, 0x03, 0xaf, 0x2d, 0xe9, 0x00, 0x0d}, o1[8] = {0x90, 0xb5, 0x04, 0x46, 0x4c, 0xf2, 0x48, 0x10};
  static const uint8_t c0[4] = {0xef, 0xf7, 0x96, 0xfc}, c1[4] = {0xef, 0xf7, 0x09, 0xfe}, nop2[4] = {0x00, 0xbf, 0x00, 0xbf};
  uint8_t *a = (uint8_t *)G(0x20bb0), *b = (uint8_t *)G(0x20bb6);
  if (!memcmp(a, c0, 4) && !memcmp(b, c1, 4) && (g_tr_row = hook8(0x20a60, o0, records_th_row, 4))) {
    memcpy(a, nop2, 4); memcpy(b, nop2, 4);                                     // the "STAGE" picture
    for (int i = 0; i < 33; i++) ((volatile int32_t *)G(0xee2370))[i] = -1;     // "1 - 1" ... "ALL"
  } else dslog("[warning] records: unexpected code, LOCAL SCORE keeps the game's own stage names");
  g_tr_flag = hook8(0x2a140, o1, records_th_flag, 5);
}
void records_hooks(void) {
  { Class_t *sk = objc_getClass("savedata"); SEL q = sel_registerName("setContinueCanNum:"); if (sk && (g_cr_o = class_lookup(sk, q))) class_add(sk, "setContinueCanNum:", cr_set); }
  Class_t *k = objc_getClass("savedata"); SEL a = sel_registerName("getLocalScore:"), b = sel_registerName("setLocalScore:record:");
  if (!k || !(g_get_o = class_lookup(k, a)) || !(g_set_o = class_lookup(k, b))) { dslog("[warning] records: savedata not found, records by difficulty are off"); return; }
  class_add(k, "getLocalScore:", rec_get); class_add(k, "setLocalScore:record:", rec_set);
  dslog("records: by difficulty (4 x 6), first credit only");
}
