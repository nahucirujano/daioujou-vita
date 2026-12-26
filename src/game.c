// DoDonPachi Blissful Death: extra iOS functions and data, watchdog, sleep/resume, measurements and game hooks.
// C++ runtime, mach time, stdio, extra Objective-C runtime calls, CoreFoundation constants, keychain.
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <kubridge.h>
#include <stdarg.h>
#include <psp2/io/fcntl.h>
#include <time.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include "objc.h"

// ---------------- C++ runtime ----------------
static void *ios_new(uint32_t n) { void *p = malloc(n ? n : 1); if (!p) dslog("[RAM-bound] [error] operator new(%u): out of memory [memory exhaustion]", n); return p; }
static void ios_delete(void *p) { free(p); }
static int ios_cxa_atexit(void (*f)(void *), void *arg, void *dso) { return 0; }   // global destructors: the game never exits
static void ios_cxa_pure_virtual(void) { dslog("[CPU-bound] [error] pure virtual function called"); dslog_flush(); for (;;) sceKernelDelayThread(1000000); }
static void ios_terminate(void) { dslog("[CPU-bound] [error] std::terminate called (C++ exception not handled)"); dslog_flush(); for (;;) sceKernelDelayThread(1000000); }
static void *ios_cxa_begin_catch(void *e) { dslog("[warning] __cxa_begin_catch called (C++ exception)"); return e; }
static void ios_unwind_resume(void *e) { dslog("[CPU-bound] [error] _Unwind_SjLj_Resume: C++ exception thrown; exceptions are not supported"); dslog_flush(); for (;;) sceKernelDelayThread(1000000); }
static int ios_personality(void) { return 0; }
static uint32_t g_typeinfo_vtbl[2][16];   // __cxxabiv1 typeinfo vtables (only used for RTTI/exceptions)

// ---------------- mach time ----------------
// mach_absolute_time in nanoseconds, timebase 1/1
static uint64_t ios_mach_absolute_time(void) { return sceKernelGetProcessTimeWide() * 1000ull; }
static int ios_mach_timebase_info(uint32_t *tb) { tb[0] = 1; tb[1] = 1; return 0; }
static int ios_host_info(uint32_t host, int flavor, int *info, uint32_t *count) {
  // HOST_BASIC_INFO (1): max_cpus, avail_cpus, memory_size, cpu_type, cpu_subtype, ...
  if (flavor == 1 && info && count && *count >= 5) { info[0] = 1; info[1] = 1; info[2] = 512 << 20; info[3] = 12; info[4] = 9; return 0; }
  return 5;   // KERN_FAILURE
}
static int g_mb_cur_max = 1;

// ---------------- stdio: to the log ----------------
char *ns_vformat(const char *fmt, va_list ap);
static int ios_printf(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt); char *t = ns_vformat(fmt, ap); va_end(ap);
  int n = strlen(t); while (n && (t[n - 1] == '\n' || t[n - 1] == '\r')) t[--n] = 0;
  if (n) dslogv("game printf: %s", t);
  free(t); return n;
}
static int ios_puts(const char *s) { dslogv("game puts: %s", s ? s : ""); return 1; }
static int ios_vsprintf(char *dst, const char *fmt, va_list ap) {
  char *t = ns_vformat(fmt, ap); int r = strlen(t); memcpy(dst, t, r + 1); free(t); return r;
}

// ---------------- float conversions (softfp) ----------------
SOFTFP static uint64_t ios_fixunssfdi(float x) { return x <= 0 ? 0 : (uint64_t)x; }
SOFTFP static double ios_floatundidf(uint64_t x) { return (double)x; }

// ---------------- extra Objective-C runtime ----------------
static int ios_class_addMethod(Class_t *c, SEL s, IMP imp, const char *types) {
  if (!c || !s) return 0;
  if (class_lookup(c, s)) { dslogv("class_addMethod %s %s: already present", class_name(c), s); }
  class_add(c, s, (void *)imp); dslog("class_addMethod -[%s %s]", class_name(c), s); return 1;
}
static void *ios_class_getInstanceMethod(Class_t *c, SEL s) {
  // Returns a non-NULL token when the method exists (callers in the game only test it for NULL)
  return c && s && class_lookup(c, s) ? (void *)class_lookup(c, s) : NULL;
}
typedef struct { int32_t *offset; const char *name, *type; uint32_t align, size; } Ivar_t;
static Ivar_t *ios_class_getInstanceVariable(Class_t *c, const char *name) {
  for (; c && name; c = c->superclass) {
    ivar_list_t *l = RO(c)->ivars; if (!l) continue;
    uint32_t es = l->entsize ? l->entsize : sizeof(Ivar_t);
    for (uint32_t i = 0; i < l->count; i++) {
      Ivar_t *v = (Ivar_t *)((uint8_t *)l->v + i * es);
      if (v->name && !strcmp(v->name, name)) return v;
    }
  }
  return NULL;
}
static const uint8_t *ios_class_getIvarLayout(Class_t *c) { return c ? RO(c)->ivarLayout : NULL; }
static const char *ios_ivar_getName(Ivar_t *v) { return v ? v->name : NULL; }
static int32_t ios_ivar_getOffset(Ivar_t *v) { return v && v->offset ? *v->offset : 0; }
static void ios_object_setIvar(id o, Ivar_t *v, id val) { if (o && v && v->offset) *(id *)((uint8_t *)o + *v->offset) = val; }
typedef struct { SEL name; const char *types; } MethodDesc;
static MethodDesc ios_protocol_getMethodDescription(void *proto, SEL s, int req, int inst) { MethodDesc d = {NULL, NULL}; return d; }

// ---------------- CoreFoundation ----------------
static double g_cf_1970 = 978307200.0;   // kCFAbsoluteTimeIntervalSince1970 (data)
static void *g_cf_alloc_default = NULL;         // kCFAllocatorDefault (NULL = default allocator)
static id g_cf_true;                            // kCFBooleanTrue
static float g_cg_identity[6] = {1, 0, 0, 1, 0, 0};   // CGAffineTransformIdentity (used by OpenFeint)
SOFTFP static void ios_CGAffineTransformMakeRotation(float *o, float a) { float c = cosf(a), s = sinf(a); o[0] = c; o[1] = s; o[2] = -s; o[3] = c; o[4] = o[5] = 0; }   // struct returned through r0
static int ios_CFNumberGetType(id n) { return 4; }   // kCFNumberSInt64Type: our NSNumber answers longLongValue
static void ios_CFStringAppendCharacters(id s, const uint16_t *ch, int n) {
  char *u = malloc(n * 3 + 1), *q = u;
  for (int i = 0; i < n; i++) { uint32_t c = ch[i];
    if (c < 0x80) *q++ = c; else if (c < 0x800) { *q++ = 0xc0 | c >> 6; *q++ = 0x80 | (c & 63); }
    else { *q++ = 0xe0 | c >> 12; *q++ = 0x80 | ((c >> 6) & 63); *q++ = 0x80 | (c & 63); } }
  *q = 0; id t = nsstring_from_cstr(u); free(u);
  MSG(s, "appendString:", t); objc_release_(t);
}

// ---------------- UIKit drawing context stack ----------------
void cg_push(void *c); void cg_pop(void);
static void ios_UIGraphicsPushContext(void *c) { cg_push(c); }
static void ios_UIGraphicsPopContext(void) { cg_pop(); }

// ---------------- keychain ----------------
// Keychain (build 2e): kept in GAME_DIR/keychain.txt. Black Label ties its purchases (save.dat PD_n / purcheck) to the
// "uniqueInstallationIdentifier" item (service = bundle id); if the item is missing at start it makes a new one and
// erases the purchases with the "switching devices" notice. Items are keyed by service|account; the value (kSecValueData)
// is kept as hex. CopyMatching: kSecReturnData -> the NSData, otherwise (kSecReturnAttributes) the query as attributes.
#define KC_FILE GAME_DIR "/keychain.txt"
#define KC_MAX 8
static struct { char key[160]; uint8_t val[256]; int len; } g_kc[KC_MAX]; static int g_kc_n = -1;
static id kc_get(id d, const char *k) { return d ? MSG(d, "objectForKey:", objc_autorelease_(nsstring_from_cstr(k))) : NULL; }
static void kc_key(id d, char *o, int n) {
  id sv = kc_get(d, "kSecAttrService"), ac = kc_get(d, "kSecAttrAccount");
  const char *a = sv ? nsstring_utf8(sv) : NULL, *b = ac ? nsstring_utf8(ac) : NULL;
  snprintf(o, n, "%s|%s", a ? a : "", b ? b : "");
}
static void kc_load(void) {
  if (g_kc_n >= 0) return;
  g_kc_n = 0; char buf[4096] = {0}; SceUID fd = sceIoOpen(KC_FILE, SCE_O_RDONLY, 0);
  if (fd < 0) return;
  int r = sceIoRead(fd, buf, sizeof buf - 1); sceIoClose(fd); if (r <= 0) return;
  for (char *l = buf; l && *l && g_kc_n < KC_MAX; ) {
    char *t = strchr(l, '\t'), *e = strchr(l, '\n'); if (!t || (e && t > e)) break;
    int kl = t - l; if (kl > 159) kl = 159; memcpy(g_kc[g_kc_n].key, l, kl); g_kc[g_kc_n].key[kl] = 0;
    int len = 0; for (char *h = t + 1; h[0] && h[1] && h[0] != '\n' && len < 256; h += 2) { unsigned v; if (sscanf(h, "%2x", &v) != 1) break; g_kc[g_kc_n].val[len++] = v; }
    g_kc[g_kc_n].len = len; g_kc_n++;
    l = e ? e + 1 : NULL;
  }
  dslog("keychain: %d item(s) loaded from keychain.txt", g_kc_n);
}
static void kc_save(void) {
  SceUID fd = sceIoOpen(KC_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); if (fd < 0) return;
  char line[160 + 520];
  for (int i = 0; i < g_kc_n; i++) { int n = snprintf(line, sizeof line, "%s\t", g_kc[i].key);
    for (int j = 0; j < g_kc[i].len; j++) n += snprintf(line + n, sizeof line - n, "%02x", g_kc[i].val[j]);
    line[n++] = '\n'; sceIoWrite(fd, line, n); }
  sceIoClose(fd);
}
static int kc_find(const char *k) { for (int i = 0; i < g_kc_n; i++) if (!strcmp(g_kc[i].key, k)) return i; return -1; }
static int ios_SecItemAdd(id attrs, id *result) {
  kc_load(); if (result) *result = NULL;
  char k[160]; kc_key(attrs, k, sizeof k);
  id v = kc_get(attrs, "kSecValueData"); int i = kc_find(k);
  if (i >= 0) { dslog("keychain: SecItemAdd %s: already there (errSecDuplicateItem)", k); return -25299; }
  if (g_kc_n >= KC_MAX) return -34;   // errSecAllocate
  i = g_kc_n++; snprintf(g_kc[i].key, sizeof g_kc[i].key, "%s", k);
  int len = v ? (int)(intptr_t)MSG(v, "length") : 0; if (len > 256) len = 256;
  if (len) memcpy(g_kc[i].val, (const void *)MSG(v, "bytes"), len);
  g_kc[i].len = len; kc_save();
  dslog("keychain: SecItemAdd %s (%d bytes), saved to keychain.txt", k, len);
  return 0;
}
static int ios_SecItemCopyMatching(id query, id *result) {
  kc_load(); if (result) *result = NULL;
  char k[160]; kc_key(query, k, sizeof k); int i = kc_find(k);
  int want_data = kc_get(query, "kSecReturnData") != NULL;
  if (i < 0) { dslog("keychain: SecItemCopyMatching %s -> not found", k); return -25300; }   // errSecItemNotFound
  if (result) {
    if (want_data) *result = objc_retain_(MSG((id)objc_getClass("NSData"), "dataWithBytes:length:", g_kc[i].val, g_kc[i].len));
    else *result = objc_retain_(MSG((id)objc_getClass("NSMutableDictionary"), "dictionaryWithDictionary:", query));
  }
  dslog("keychain: SecItemCopyMatching %s -> found (%s)", k, want_data ? "data" : "attributes");
  return 0;
}
static int ios_SecItemDelete(id query) {
  kc_load(); char k[160]; kc_key(query, k, sizeof k); int i = kc_find(k);
  if (i < 0) return -25300;
  g_kc[i] = g_kc[--g_kc_n]; kc_save(); dslog("keychain: SecItemDelete %s", k); return 0;
}

static void ios_dyld_stub_binder(void) { dslog("[CPU-bound] [error] dyld_stub_binder called (lazy symbol not bound)"); }

uintptr_t mushi_resolve_symbol(const char *name) {
  static const struct { const char *n; void *p; } t[] = {
    {"__Znwm", ios_new}, {"__ZdlPv", ios_delete}, {"___cxa_atexit", ios_cxa_atexit}, {"___cxa_pure_virtual", ios_cxa_pure_virtual},
    {"__ZSt9terminatev", ios_terminate}, {"___cxa_begin_catch", ios_cxa_begin_catch}, {"__Unwind_SjLj_Resume", ios_unwind_resume},
    {"___gxx_personality_sj0", ios_personality}, {"___objc_personality_v0", ios_personality},
    {"__ZTVN10__cxxabiv117__class_type_infoE", g_typeinfo_vtbl[0]}, {"__ZTVN10__cxxabiv120__si_class_type_infoE", g_typeinfo_vtbl[1]},
    {"_mach_absolute_time", ios_mach_absolute_time}, {"_mach_timebase_info", ios_mach_timebase_info}, {"_host_info", ios_host_info},
    {"___mb_cur_max", &g_mb_cur_max},
    {"_printf", ios_printf}, {"_puts", ios_puts}, {"_vsprintf", ios_vsprintf},
    {"___fixunssfdi", ios_fixunssfdi}, {"___floatundidf", ios_floatundidf},
    {"_class_addMethod", ios_class_addMethod}, {"_class_getInstanceMethod", ios_class_getInstanceMethod},
    {"_class_getInstanceVariable", ios_class_getInstanceVariable}, {"_class_getIvarLayout", ios_class_getIvarLayout},
    {"_ivar_getName", ios_ivar_getName}, {"_ivar_getOffset", ios_ivar_getOffset}, {"_object_setIvar", ios_object_setIvar},
    {"_protocol_getMethodDescription", ios_protocol_getMethodDescription},
    {"_kCFAbsoluteTimeIntervalSince1970", &g_cf_1970}, {"_kCFAllocatorDefault", &g_cf_alloc_default}, {"_kCFBooleanTrue", &g_cf_true},
    {"_CFNumberGetType", ios_CFNumberGetType}, {"_CFStringAppendCharacters", ios_CFStringAppendCharacters},
    {"_UIGraphicsPushContext", ios_UIGraphicsPushContext}, {"_UIGraphicsPopContext", ios_UIGraphicsPopContext},
    {"_SecItemAdd", ios_SecItemAdd}, {"_SecItemCopyMatching", ios_SecItemCopyMatching}, {"_SecItemDelete", ios_SecItemDelete},
    {"dyld_stub_binder", ios_dyld_stub_binder},
    {"_CGAffineTransformIdentity", g_cg_identity}, {"_CGAffineTransformMakeRotation", ios_CGAffineTransformMakeRotation},
  };
  if (!g_cf_true && objc_getClass("NSNumber")) g_cf_true = objc_retain_(MSG((id)objc_getClass("NSNumber"), "numberWithBool:", 1));
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) if (!strcmp(t[i].n, name)) return (uintptr_t)t[i].p;
  return 0;
}

// ---------------- frame time breakdown (measurement) ----------------
// g_t_mainloop = the game's logic of a frame (everything in -drawFrame before -drawGame); reported every 5 s together with
// the time spent drawing and presenting (uikit.c).
uint64_t g_t_mainloop;
volatile uint32_t g_mainloop_count;
void lowfix_report(void);
// ---------------- helpers ----------------
static int in_image(uintptr_t p, uint32_t len) { return p >= g_base && p + len <= g_base + g_vmsize && !(p & 3); }
static uint32_t block_end(uintptr_t p) {   // end of the memory block that contains p (0 = not valid memory)
  if (!p || (p & 3)) return 0;
  if (in_image(p, 4)) return (uint32_t)(g_base + g_vmsize);
  SceKernelMemBlockInfo mi; memset(&mi, 0, sizeof mi); mi.size = sizeof mi;
  if (sceKernelGetMemBlockInfoByAddr((void *)p, &mi) < 0) return 0;
  return (uint32_t)((uintptr_t)mi.mappedBase + mi.mappedSize);
}
static int readable(uintptr_t p, uint32_t len) { uint32_t e = block_end(p); return e && p + len <= e; }

#define GB(a) (*(volatile uint8_t *)(g_base + (a) - g_vmbase))
#define GW(a) (*(volatile uint32_t *)(g_base + (a) - g_vmbase))
// ---- memory measurement (stage 2, Black Label: packOnMemory_bl.dat is 152.5 MiB against Futari's 115 MiB) ----
// Every 10 s and at each new peak above 90 % of the heap: heap in use (newlib mallinfo), its peak, and free memory.
#include <malloc.h>
static void mem_report(void) {
  static uint32_t peak, last_log_frame, warned; extern int _newlib_heap_size_user;
  struct mallinfo mi = mallinfo(); uint32_t used = (uint32_t)mi.uordblks, heap = (uint32_t)_newlib_heap_size_user;
  int newpeak = used > peak; if (newpeak) peak = used;
  if (g_mainloop_count - last_log_frame >= (DS_VERBOSE ? 600 : 3600) || (newpeak && used > heap / 10 * 9 && !warned)) {
    if (used > heap / 10 * 9) warned = 1;
    last_log_frame = g_mainloop_count;
    SceKernelFreeMemorySizeInfo fm = {sizeof(fm)}; sceKernelGetFreeMemorySize(&fm);
    dslog("%s memory: heap in use %u KiB (peak %u KiB) of %u KiB, heap arena %u KiB; free outside the heap %u KiB (user), %u KiB (CDRAM)",
          peak > heap / 10 * 9 ? "[RAM-bound] [warning] heap almost full [memory pressure]" : "[RAM-bound] [OK]",
          used >> 10, peak >> 10, heap >> 10, (uint32_t)mi.arena >> 10, fm.size_user >> 10, fm.size_cdram >> 10);
  }
}
extern uint64_t g_t_compose, g_t_swap, g_t_pace; void gfx_phase_mainloop(int inside, uint64_t ml_us); uint32_t pad_wait_take(void);
// Sprites of the frame: the game fills one list (count at game+0x1235350) and empties it before -drawGame returns, so it is
// read when the list is sent, in -[iphoneOT OtRender:] (measurement only).
static uint32_t g_spr_now; static IMP g_otrender_orig;
IMPL static void otRender_count(id self, SEL c, int k) {
  uint32_t n = *(volatile uint32_t *)(g_base + 0x1235350 - g_vmbase); if (n <= 20000 && n > g_spr_now) g_spr_now = n;
  ((IMPL void (*)(id, SEL, int))g_otrender_orig)(self, c, k);
}
static uint32_t sprites_drawn(void) { uint32_t n = g_spr_now; g_spr_now = 0; return n; }
// ---------------- frame measurement ----------------
// -[daioujouViewController drawFrame] (0xa255) = logic of the scene, then -drawGame (0xa2cd) = drawing. During play most
// of the logic is one call to game+0xbb88, the arcade's translated 68000 program for one frame (timed by pad.c).
static IMP g_drawframe_orig, g_drawgame_orig; static uint64_t g_df_t0;
volatile uint32_t g_ssd_total;   // sprites drawn (all frames), for the slow-frame lines of uikit.c
extern uint64_t g_core_us; volatile uint32_t g_ssd_calls;
static struct { uint64_t core, core_max, draw, draw_max; uint32_t n, spr, spr_max, msg, msg_max; uint64_t t; } W;
static void play_report(uint64_t now) {
  if (!DS_VERBOSE) return;
  if (!W.t) W.t = now;
  if (now - W.t < 5000000) return;
  if (W.n) dslog("[CPU-bound: one core, main thread] play, %u frames in 5 s: 68000 program %.2f ms avg, %.2f max; drawing %.2f avg, %.2f max; "
                 "sprites %u avg, %u max; messages %u avg, %u max; game+0xc3e0 (difficulty) answered yes %u",
                 (unsigned)W.n, W.core / 1000.0 / W.n, W.core_max / 1000.0, W.draw / 1000.0 / W.n, W.draw_max / 1000.0,
                 (unsigned)(W.spr / W.n), (unsigned)W.spr_max, (unsigned)(W.msg / W.n), (unsigned)W.msg_max, (unsigned)pad_wait_take());
  memset(&W, 0, sizeof W); W.t = now;
}
volatile int g_cur_loadid = -1;   // (texture diagnostics of gl.c)
static void msg_bench(id self);
IMPL static void drawGame_timed(id self, SEL c) {
  extern int pad_in_play(void);
  uint64_t t0 = sceKernelGetProcessTimeWide(), ml = t0 - g_df_t0;
  g_t_mainloop += ml; gfx_phase_mainloop(0, ml);
  uint64_t s_cp = g_t_compose, s_sw = g_t_swap, s_pc = g_t_pace;
  extern volatile uint32_t g_msg_calls, g_ic_hits; uint32_t m0 = g_msg_calls + g_ic_hits;
  extern int pad_screen_size(int, int); int own = pad_screen_size(0, 0);
  ((IMPL void (*)(id, SEL))g_drawgame_orig)(self, c);
  pad_screen_size(1, own);
  uint64_t dr = sceKernelGetProcessTimeWide() - t0, wait = (g_t_compose - s_cp) + (g_t_swap - s_sw) + (g_t_pace - s_pc);
  dr = dr > wait ? dr - wait : 0;
  uint32_t ns = sprites_drawn(); g_ssd_total += ns; g_ssd_calls = ns;
  if (pad_in_play()) {
    uint32_t m = g_msg_calls + g_ic_hits - m0;
    static int bn; if (DS_VERBOSE && ++bn == 200) msg_bench(self);
    W.n++; W.core += g_core_us; if (g_core_us > W.core_max) W.core_max = g_core_us;
    { extern void records_run_frame(void); records_run_frame(); }
    { void pad_run_frame(uint32_t core, uint32_t draw, uint32_t spr); pad_run_frame((uint32_t)g_core_us, (uint32_t)dr, ns); }
    W.draw += dr; if (dr > W.draw_max) W.draw_max = dr;
    W.spr += ns; if (ns > W.spr_max) W.spr_max = ns; W.msg += m; if (m > W.msg_max) W.msg_max = m;
  }
}
// GAME SPEED (Options menu): 60 = every refresh of the Vita (59.94) is a step of the game, as on the iPhone; 59.17 = the
// arcade board: one refresh in ~77 shows the last picture again. Only while the game is running (not in pause or menus).
static int speed_hold(void) {
  extern int ov_game_speed(void), pad_in_play(void), pad_game_running(void); extern void gfx_repeat(void);
  static double acc; static uint64_t t0; static uint32_t steps, holds;
  if (!pad_in_play() || !pad_game_running()) { acc = 0; t0 = 0; return 0; }
  uint64_t now = sceKernelGetProcessTimeWide();
  if (!t0) { t0 = now; steps = holds = 0; }
  if (now - t0 >= 30000000) {
    dslogv("game speed: %s, %.2f steps per second in %.0f s (%u pictures repeated)", ov_game_speed() ? "59.17 (PCB)" : "60 (iPhone)", steps * 1e6 / (now - t0), (now - t0) / 1e6, (unsigned)holds);
    t0 = now; steps = holds = 0; }
  if (ov_game_speed() && (acc += 59.94 / 59.17 - 1.0) >= 1.0) { acc -= 1.0; holds++; gfx_repeat(); return 1; }
  steps++; return 0;
}
static void bgm_report(void);
IMPL static void drawFrame_timed(id self, SEL c) {
  if (speed_hold()) return;
  g_mainloop_count++;
  { extern void records_frame(void); records_frame(); } bgm_report();
  mem_report();
  gfx_phase_mainloop(1, 0);   // drawing detail (gl.c): what happens inside the logic is counted apart
  g_core_us = 0;
  g_df_t0 = sceKernelGetProcessTimeWide();
  play_report(g_df_t0);
  ((IMPL void (*)(id, SEL))g_drawframe_orig)(self, c);
  { void slowdown_note(unsigned us, int n); slowdown_note(0, 0); }
}
// ---------------- watchdog: main-thread stall diagnosis (Game Over hang) ----------------
// If the main run loop has not completed an iteration for 3 s, the log gets: what the main thread was running
// (breadcrumb set by the run loop), the state of every thread of the port, and then, once each, every wait
// function that is called while stalled, with the thread and the game address that called it.
volatile uint32_t g_loop_iter; const char *volatile g_crumb = "start"; volatile const char *g_crumb_sel = "";
volatile int g_stall;
static SceUID g_wd_uids[24]; static const char *g_wd_names[24]; static int g_wd_n;
void wd_register(SceUID uid, const char *name) { if (g_wd_n < 24) { g_wd_uids[g_wd_n] = uid; g_wd_names[g_wd_n] = name; g_wd_n++; } }
static const char *addr_txt(void *ra, char *b) {
  uintptr_t a = (uintptr_t)ra;
  if (a >= g_base && a < g_base + g_vmsize) sprintf(b, "game+%#x", GAMEADDR(a)); else sprintf(b, "eboot:%p", ra);
  return b;
}
void stall_note(const char *what, void *ra, const char *extra) {
  if (!g_stall) return;
  static struct { const char *w; void *ra; SceUID t; } seen[48]; static int n;
  SceUID t = sceKernelGetThreadId();
  for (int i = 0; i < n; i++) if (seen[i].w == what && seen[i].ra == ra && seen[i].t == t) return;
  if (n >= 48) return;
  seen[n].w = what; seen[n].ra = ra; seen[n].t = t; n++;
  extern int threads_is_main(void);
  char b[32]; SceKernelThreadInfo ti; ti.size = sizeof(ti); const char *nm = "?";
  if (sceKernelGetThreadInfo(t, &ti) >= 0) nm = ti.name;
  dslog("[CPU-bound] stall: %s thread '%s' waiting in %s%s%s, called from %s", threads_is_main() ? "MAIN" : "other", nm, what,
        extra ? " " : "", extra ? extra : "", addr_txt(ra, b));
}
static void wd_threads(const char *when) {
  static const char *st[] = {"?", "running", "ready", "?", "standby", "?", "?", "?", "waiting"};
  for (int i = 0; i < g_wd_n; i++) {
    SceKernelThreadInfo ti; ti.size = sizeof(ti);
    if (sceKernelGetThreadInfo(g_wd_uids[i], &ti) < 0) continue;   // ended
    dslog("  %s thread '%s' (%s): status %s (%u), wait type %#x on %#x, priority %d, core %d, CPU time %llu us",
          when, ti.name, g_wd_names[i], ti.status <= 8 ? st[ti.status] : "dormant/dead", ti.status, ti.waitType, ti.waitId,
          ti.currentPriority, ti.currentCpuId, (unsigned long long)ti.runClocks);
  }
}
static int wd_thread(SceSize n, void *p) {
  uint32_t last = g_loop_iter, lastml = g_mainloop_count; int still = 0, reported = 0;
  for (;;) {
    sceKernelDelayThread(500000);
    { void lowfix_report(void); lowfix_report(); }
    { static int reg; extern int threads_main_uid(void); if (!reg && threads_main_uid()) { reg = 1; wd_register(threads_main_uid(), "main thread"); } }
    uint32_t it = g_loop_iter;
    if (it != last) { last = it; lastml = g_mainloop_count;
      if (reported) { dslog("stall: the main loop is running again"); g_stall = 0; reported = 0; } still = 0; continue; }
    if (++still == 6 && !reported) {   // 3 s
      reported = 1;
      dslog("[CPU-bound] stall: main-thread stall, the main loop has not advanced for 3 s (inside: %s %s; game logic frames %s)",
            g_crumb, g_crumb_sel ? (const char *)g_crumb_sel : "", g_mainloop_count != lastml ? "still advancing" : "stopped");
      wd_threads("at 3 s:");
      g_stall = 1;
    }
    if (still == 16 && reported) { dslog("stall: 8 s (CPU time growing = busy loop, not a wait)"); wd_threads("at 8 s:"); }
  }
  return 0;
}
void watchdog_start(void) {
  SceUID t = sceKernelCreateThread("mh_watchdog", wd_thread, 0x10000100 - 0x20, 0x4000, 0, 0, NULL);
  if (t >= 0) sceKernelStartThread(t, 0, NULL);
}

// ---------------- sleep / resume (1.01) ----------------
// One log line when the Vita goes to sleep and one when it wakes up; on resume the CPU speed is set again (gl.c).
static int power_cb(int id, int count, int notify, void *common) {
  static int asleep;   // the system and the app notices both arrive: one line per sleep and per wake
  if ((notify & (SCE_POWER_CB_SYSTEM_SUSPEND | SCE_POWER_CB_APP_SUSPEND)) && !asleep) { asleep = 1; dslog("power: the Vita is going to sleep"); dslog_flush(); }
  if (notify & (SCE_POWER_CB_SYSTEM_RESUME | SCE_POWER_CB_APP_RESUME)) {
    if (asleep) { asleep = 0; dslog("power: the Vita woke up (CPU %d MHz)", scePowerGetArmClockFrequency()); }
    void gfx_clock_reapply(void); gfx_clock_reapply(); }   // (on every resume, logged or not)
  return 0;
}
static int power_thread(SceSize n, void *p) {
  SceUID cb = sceKernelCreateCallback("power_cb", 0, power_cb, NULL);
  int r = cb >= 0 ? scePowerRegisterCallback(cb) : cb;
  dslog("power: sleep / resume callback %s (%#x)", r >= 0 ? "registered" : "NOT registered", r);
  for (;;) sceKernelDelayThreadCB(1000000);
  return 0;
}
static void power_watch_start(void) {
  SceUID t = sceKernelCreateThread("mh_power", power_thread, 0x10000100 - 0x20, 0x4000, 0, 0, NULL);
  if (t >= 0) sceKernelStartThread(t, 0, NULL);
}

#define G(a) (g_base + (a) - g_vmbase)
// Inline caches (objc.c ic_entry): every "blx objc_msgSend" of the game's __text (ic_sites.h, 2,249 sites from a
// scan of 1.0.8) is checked here (a BLX to the objc_msgSend stub A_MSGSEND) and pointed to its own block.
#include "ic_sites.h"
uint32_t g_ic_nblocks; extern uintptr_t g_ic_area; extern volatile int g_ic_ready; extern volatile uint32_t g_ic_hits, g_ic_fills;
void ic_entry(void);
static int blx_target(uint32_t site_real, uint32_t site_vm, uint32_t *tgt_vm) {   // Thumb-2 BLX <imm> (T2) at a site
  uint16_t h1 = *(uint16_t *)(uintptr_t)site_real, h2 = *(uint16_t *)(uintptr_t)(site_real + 2);
  if ((h1 & 0xf800) != 0xf000 || (h2 & 0xd001) != 0xc000) return 0;
  uint32_t S = (h1 >> 10) & 1, J1 = (h2 >> 13) & 1, J2 = (h2 >> 11) & 1;
  uint32_t I1 = !(J1 ^ S), I2 = !(J2 ^ S);
  uint32_t imm = (S << 24) | (I1 << 23) | (I2 << 22) | ((h1 & 0x3ff) << 12) | (((h2 >> 1) & 0x3ff) << 2);
  int32_t off = (int32_t)(imm << 7) >> 7;
  *tgt_vm = ((site_vm + 4) & ~3u) + off; return 1;
}
static int blx_encode(uint32_t site_real, uint32_t target_real) {
  int32_t off = (int32_t)(target_real - ((site_real + 4) & ~3u));
  if (off < -(1 << 24) || off >= (1 << 24) || (off & 3)) return 0;
  uint32_t imm = (uint32_t)off & 0x1ffffff, S = imm >> 24, I1 = (imm >> 23) & 1, I2 = (imm >> 22) & 1;
  uint32_t J1 = !I1 ^ S, J2 = !I2 ^ S;
  uint16_t h1 = 0xf000 | (S << 10) | ((imm >> 12) & 0x3ff), h2 = 0xc000 | (J1 << 13) | (J2 << 11) | (((imm >> 2) & 0x3ff) << 1);
  *(uint16_t *)(uintptr_t)site_real = h1; *(uint16_t *)(uintptr_t)(site_real + 2) = h2; return 1;
}
static void ic_make_block(uint32_t *b) { b[0] = 0xe28fc004; b[1] = 0xe51ff004; b[2] = (uint32_t)(uintptr_t)ic_entry; b[3] = 0; b[4] = 0; b[5] = 0; }
static void ic_install(void) {
  if (!g_ic_area) return;
  uint32_t ok = 0, skip = 0, far = 0;
  g_ic_nblocks = IC_NSITES + 1;   // + one block for the cost measurement (ic_bench)
  for (uint32_t i = 0; i < g_ic_nblocks; i++) ic_make_block((uint32_t *)(g_ic_area + i * IC_BLOCK));
  kuKernelFlushCaches((void *)g_ic_area, g_ic_nblocks * IC_BLOCK);
  g_ic_ready = 1;
  for (uint32_t i = 0; i < IC_NSITES; i++) {
    uint32_t vm = ic_sites[i], real = (uint32_t)G(vm), t;
    if (!blx_target(real, vm, &t) || t != A_MSGSEND) { skip++; continue; }   // replaced code or not a call
    if (!blx_encode(real, (uint32_t)(g_ic_area + i * IC_BLOCK))) { far++; continue; }
    ok++;
  }
  kuKernelFlushCaches((void *)G(0x1000), 0xee5000);
  dslog("message call sites: %u of %u use an inline cache (%u skipped: not a call to objc_msgSend any more, %u out of reach)",
        ok, (unsigned)IC_NSITES, skip, far);
}
void ios_objc_msgSend(void); void gfx_set_msg_cost(double); void gfx_set_ic_cost(double);
double ic_bench(id o, SEL s, uint32_t (*direct)(id, SEL)) {   // us per message through a site's cache minus a direct call (pad.c)
  if (!g_ic_ready) return -1;
  uint32_t (*site)(id, SEL) = (uint32_t (*)(id, SEL))(g_ic_area + IC_NSITES * IC_BLOCK);
  volatile uint32_t sink = site(o, s);   // fills the block
  const int N = 4000;
  uint64_t t0 = sceKernelGetProcessTimeWide();
  for (int i = 0; i < N; i++) sink += direct(o, s);
  uint64_t t1 = sceKernelGetProcessTimeWide();
  for (int i = 0; i < N; i++) sink += site(o, s);
  uint64_t t2 = sceKernelGetProcessTimeWide();
  (void)sink;
  double c = ((double)(t2 - t1) - (double)(t1 - t0)) / N; return c < 0 ? 0 : c;
}

// Cost of a message through the port against a direct call to the same small getter (once, test builds; gl.c slowdown check)
static void msg_bench(id self) {
  SEL s = sel_registerName("isAnimating"); IMP f = msg_lookup(self, s); if (!f) return;
  uint32_t (*direct)(id, SEL) = (uint32_t (*)(id, SEL))f, (*viamsg)(id, SEL) = (uint32_t (*)(id, SEL))(uintptr_t)ios_objc_msgSend;
  volatile uint32_t sink = 0; const int N = 4000;
  uint64_t t0 = sceKernelGetProcessTimeWide(); for (int i = 0; i < N; i++) sink += direct(self, s);
  uint64_t t1 = sceKernelGetProcessTimeWide(); for (int i = 0; i < N; i++) sink += viamsg(self, s);
  uint64_t t2 = sceKernelGetProcessTimeWide(); (void)sink;
  double c = ((double)(t2 - t1) - (double)(t1 - t0)) / N; gfx_set_msg_cost(c < 0 ? 0 : c);
  gfx_set_ic_cost(ic_bench(self, s, direct));
}
// ---------------- fix: hang when a tune that is not looped ends (Futari build 8) ----------------
// -[evacBgmPlayer dealloc] (0x1621d) waits until its streaming thread isFinished. That thread only ends when cancelFlag
// (ivar 0x98) is set, and only -stop sets it, and only while isPlaying (ivar 0x10) is true. A tune that ended by itself has
// isPlaying 0: its player, released later, would wait for ever. The flag is set before the original dealloc.
static IMP g_bgm_dealloc_orig;
// Music changes froze a frame for 0.10-0.13 s in the test build 1b: each step is timed to see which one costs it.
static void bgm_note(const char *what, uint64_t t0) {
  uint64_t us = sceKernelGetProcessTimeWide() - t0; static int n;
  if (DS_VERBOSE && us > 3000 && n < 400) { n++; dslog("[CPU-bound: main-thread stall] music change: %s took %.1f ms", what, us / 1000.0); }
}
#define BGM_TIMED(fn, sel) static IMP fn##_o; IMPL static uint32_t fn(id s, SEL c, uint32_t a, uint32_t b) { \
  uint64_t t0 = sceKernelGetProcessTimeWide(); uint32_t r = ((IMPL uint32_t (*)(id, SEL, uint32_t, uint32_t))fn##_o)(s, c, a, b); bgm_note(sel, t0); return r; }
BGM_TIMED(bgm_load, "loadAudioWithFileID:mode:") BGM_TIMED(bgm_unit, "prepareAudioUnitWithFileID:") BGM_TIMED(bgm_stop, "stop") BGM_TIMED(bgm_play, "play")
// Music buffer (3a): each block the mixer asks for, how much was left; an empty buffer is a gap in the sound.
// evacBgmPlayer: +0x11 paused, +0x12 done, +0x14 channels, +0x18 rate, +0x1c bits, +0x6c tune, +0x78 buffer size, +0x80 free bytes.
static IMP g_bgm_cb_o;
static struct { id self; volatile int tune, ms; volatile uint32_t blocks, empty, low_ms; } B; static volatile uint32_t g_bgm_changes; static struct { int tune; uint32_t blocks, empty, low_ms, ms; } B_last;
IMPL static int bgm_cb(id s, SEL c, uint32_t n, uint32_t a, uint32_t b, uint32_t d, uint32_t e) {
  uint8_t *o = (uint8_t *)s; uint32_t bps = *(uint32_t *)(o + 0x14) * *(uint32_t *)(o + 0x1c) / 8 * *(uint32_t *)(o + 0x18);
  if (B.self != s || B.tune != *(int *)(o + 0x6c)) {
    if (B.blocks) { B_last.tune = B.tune; B_last.blocks = B.blocks; B_last.empty = B.empty; B_last.low_ms = B.low_ms; B_last.ms = B.ms; g_bgm_changes++; }
    B.self = s; B.tune = *(int *)(o + 0x6c); B.blocks = B.empty = 0; B.low_ms = 99999; }
  if (bps && !o[0x11] && !o[0x12]) {
    uint32_t have = *(uint32_t *)(o + 0x78) - *(uint32_t *)(o + 0x80), need = n * (*(uint32_t *)(o + 0x14) * *(uint32_t *)(o + 0x1c) / 8), ms = (uint32_t)((uint64_t)have * 1000 / bps);
    B.ms = (uint32_t)((uint64_t)*(uint32_t *)(o + 0x78) * 1000 / bps); B.blocks++; if (B.blocks > 12) { if (have < need) B.empty++; if (ms < B.low_ms) B.low_ms = ms; } }   // (the first blocks: the tune is still being filled)
  return ((IMPL int (*)(id, SEL, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))g_bgm_cb_o)(s, c, n, a, b, d, e);
}
int game_bgm_tune(void) { return B.tune; }
static void bgm_report(void) {   // main thread, every frame
  static uint32_t ch, em; static int tune; static uint64_t last; extern volatile uint32_t g_syn_timeouts;
  if (g_bgm_changes != ch) { ch = g_bgm_changes; em = 0;
    if (DS_VERBOSE || B_last.empty) dslog("%s music: tune %d finished, %u blocks, %u empty; lowest buffer %u ms of %u; lock timeouts %u", B_last.empty ? "[CPU-bound: refill thread late on core 1]" : "[OK]",
          B_last.tune, (unsigned)B_last.blocks, (unsigned)B_last.empty, (unsigned)B_last.low_ms, (unsigned)B_last.ms, (unsigned)g_syn_timeouts); }
  uint64_t now = sceKernelGetProcessTimeWide(); if (tune != B.tune) { tune = B.tune; em = 0; }
  if (B.empty > em && now - last > 1000000) { last = now; em = B.empty; dslog("[CPU-bound: refill thread late on core 1] music: gap in tune %d (%u empty blocks so far)", tune, (unsigned)em); }
}
volatile int g_bgm_releasing;   // ios_usleep: the streaming thread's 50 ms naps are cut short while a player is released
IMPL static void bgm_dealloc(id self, SEL c) {
  uint64_t t0 = sceKernelGetProcessTimeWide();
  uint8_t *o = (uint8_t *)self;
  { static int k; if (k++ < 20) dslogv("music: player %p released (playing %d, cancel flag %d)", self, o[0x10], o[0x98]); }
  o[0x98] = 1;
  g_bgm_releasing++;
  ((IMPL void (*)(id, SEL))g_bgm_dealloc_orig)(self, c);
  g_bgm_releasing--; bgm_note("dealloc", t0);
}
// ---------------- online services: off ----------------
IMPL static int off_no(id self, SEL c) { static int n; if (n++ < 20) dslog("online: %s -> NO (offline)", c ? (const char *)c : "?"); return 0; }
IMPL static void off_nop(id self, SEL c) { static int n; if (n++ < 20) dslog("online: %s ignored (offline)", c ? (const char *)c : "?"); }
IMPL static int off_url(id self, SEL c, id url) { dslog("online: openURL ignored"); return 0; }
// ---------------- small iOS methods this game uses and the earlier ports did not ----------------
IMPL static int X_api1(id s, SEL c) { return 1; }              // -[EAGLContext API]: OpenGL ES 1
IMPL static id X_nil(id s, SEL c) { return NULL; }
IMPL static id X_self(id s, SEL c) { return s; }
IMPL static void X_nop(id s, SEL c) {}
IMPL static int X_getCString(id s, SEL c, char *b, uint32_t max, uint32_t enc) {
  const char *u = nsstring_utf8(s); uint32_t n = u ? strlen(u) : 0; if (!b || n + 1 > max) return 0;
  memcpy(b, u ? u : "", n + 1); return 1;
}
IMPL static id X_spinner(id s, SEL c, int style) { return MSG(s, "init"); }
static void add_if(const char *cls, const char *sel, void *fn, int meta) {
  Class_t *k = objc_getClass(cls); if (!k) { dslog("[warning] class %s not found (-%s)", cls, sel); return; }
  if (meta) class_add_meta(k, sel, fn); else class_add(k, sel, fn);
}
static void ios_extras(void) {
  add_if("EAGLContext", "API", X_api1, 0);
  add_if("NSString", "getCString:maxLength:encoding:", X_getCString, 0);
  add_if("UIActivityIndicatorView", "initWithActivityIndicatorStyle:", X_spinner, 0);
  add_if("UIActivityIndicatorView", "setActivityIndicatorViewStyle:", X_nop, 0);
  add_if("UIActivityIndicatorView", "startAnimating", X_nop, 0); add_if("UIActivityIndicatorView", "stopAnimating", X_nop, 0);
  add_if("UITextView", "scrollRangeToVisible:", X_nop, 0); add_if("UIButton", "setTintColor:", X_nop, 0);
  add_if("UIImage", "resizableImageWithCapInsets:", X_self, 0);
  add_if("UIAccelerometer", "sharedAccelerometer", X_nil, 1);
  add_if("NSMutableURLRequest", "requestWithURL:", X_nil, 1); add_if("NSURLConnection", "connectionWithRequest:delegate:", X_nil, 1);
  add_if("NSSet", "setWithArray:", X_nil, 1);                  // (only for the shop's product request, never sent)
  add_if("UIViewController", "dismissModalViewControllerAnimated:", X_nop, 0);
}
static void hook_i(Class_t *k, const char *cls, const char *sel, void *fn, IMP *orig) {
  IMP o = k ? class_lookup(k, sel_registerName(sel)) : NULL;
  if (orig) *orig = o;
  if (!o) { dslog("[warning] -[%s %s] not found: hook not installed", cls, sel); return; }
  class_add(k, sel, fn);
}
void mushi_hooks(void) {
  watchdog_start();
  power_watch_start();
  ios_extras();
  Class_t *k;
  if ((k = objc_getClass("evacGCManager"))) { class_add_meta(k, "isGameCenterAvailable", off_no); dslog("Game Center: off"); }
  else dslog("[warning] evacGCManager not found");
  hook_i(objc_getClass("caveNews"), "caveNews", "checkUpdate", off_nop, NULL);   // the news server is closed
  if ((k = objc_getClass("UIApplication"))) class_add(k, "openURL:", off_url);   // CAVE WORLD button
  hook_i(objc_getClass("evacBgmPlayer"), "evacBgmPlayer", "dealloc", bgm_dealloc, &g_bgm_dealloc_orig);
  { Class_t *b = objc_getClass("evacBgmPlayer");
    hook_i(b, "evacBgmPlayer", "loadAudioWithFileID:mode:", bgm_load, &bgm_load_o); hook_i(b, "evacBgmPlayer", "prepareAudioUnitWithFileID:", bgm_unit, &bgm_unit_o);
    hook_i(b, "evacBgmPlayer", "stop", bgm_stop, &bgm_stop_o); hook_i(b, "evacBgmPlayer", "play", bgm_play, &bgm_play_o); }
  k = objc_getClass("daioujouViewController");
  hook_i(objc_getClass("evacBgmPlayer"), "evacBgmPlayer", "renderCallbackForFileBaseFileID:ioActionFlags:inTimeStamp:inBusNumber:ioData:", bgm_cb, &g_bgm_cb_o);
  { extern void records_hooks(void); records_hooks(); }
  hook_i(k, "daioujouViewController", "drawGame", drawGame_timed, &g_drawgame_orig);
  hook_i(objc_getClass("iphoneOT"), "iphoneOT", "OtRender:", otRender_count, &g_otrender_orig);
  if (g_drawgame_orig) hook_i(k, "daioujouViewController", "drawFrame", drawFrame_timed, &g_drawframe_orig);
  ic_install();   // last: after every code patch and replaced method
}
