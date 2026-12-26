// MUSIC option (4a): the Xbox 360 soundtracks (Stereo and Arrange) instead of the iPhone music.
// Nothing of them is in the VPK: each player copies ddo_bgm_WaveBank.xwb from their own Xbox 360 disc (or the smaller file
// made from it by the PC tool, same format) to ux0:data/daioujou/.
//
// The game's own player keeps running as always (its timing, pauses, stops and tune numbers are used by the game and by
// records.c); only its sound is replaced, in the mixer (audio.c, au_mix). A thread on core 2, below the mixer's priority,
// keeps a ring of 1.4 s filled from the file; the loop points come from the file itself.
//
// Wave bank: big-endian, "DNBW", 41 tracks of 16-bit stereo PCM at 48 kHz, 24 bytes per entry (flags and length, format,
// offset, bytes, loop start, loop length, in samples). In the smaller file the tracks left out have 0 bytes.
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
#include "objc.h"

#define N_ENT 41
#define N_TUNE 13
#define RING 65536u                 // frames (1.37 s)
#define CHUNK 8192u                 // frames per read (32 KiB)
static const char *const g_files[] = {GAME_DIR "/DOJ_Music_X360.xwb", GAME_DIR "/ddo_bgm_WaveBank.xwb"};
// game tune number -> track: 0 select/menus, 1 and 4-7 stages 1-5, 2 boss, 3 stage clear, 8 last boss 1, 9 last boss 2,
// 10 game over, 11 name entry (Local Score), 12 ending
static const uint8_t g_map[2][N_TUNE] = {
  {34, 36, 28, 35, 37, 38, 39, 40, 31, 32, 30, 33, 29},   // Stereo
  { 7,  9,  2,  8, 10, 11, 12, 13,  4,  5,  3,  6,  0}};  // Arrange (0 = the full ending)
typedef struct { uint32_t off, frames, ls, ll; } Trk;
static Trk g_trk[N_ENT]; static int g_have[2]; static const char *g_path;

static int16_t *g_ring; static uint8_t *g_tmp; static SceUID g_sema = -1;
static volatile uint32_t g_want_id, g_ready_id;      // the mixer writes want, the reader answers ready
static volatile int g_want_trk; static volatile uint32_t g_want_pos;
static volatile uint32_t g_r, g_w; static volatile int g_eof;   // ring positions (frames, free running): r mixer, w reader
static int g_last_gain;
// measurements (one track at a time)
static volatile uint32_t m_empty, m_low, m_blocks; static uint32_t m_reads, m_max_us, m_err; static uint64_t m_us, m_bytes, m_t0; static volatile uint32_t m_delay_us;

static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int fmt_ok(uint32_t f) { return (f & 3) == 0 && ((f >> 2) & 7) == 2 && ((f >> 5) & 0x3ffff) == 48000 && (f >> 31); }
// Reads the header. Returns the soundtracks found (bit 0 Stereo, bit 1 Arrange), or -1 if it is not the right file.
static int parse(const uint8_t *h, uint32_t n, uint64_t size) {
  if (n < 2048 || memcmp(h, "DNBW", 4)) return -1;
  uint32_t bank = be(h + 12), meta = be(h + 20), data = be(h + 44);
  if (bank + 80 > n || be(h + bank + 4) != N_ENT || be(h + bank + 72) != 24 || meta + N_ENT * 24 > n) return -1;
  for (int i = 0; i < N_ENT; i++) {
    const uint8_t *e = h + meta + 24 * i; Trk *t = &g_trk[i]; memset(t, 0, sizeof *t);
    uint32_t off = be(e + 8), len = be(e + 12);
    if (!len || !fmt_ok(be(e + 4)) || (uint64_t)data + off + len > size) continue;   // (left out by the tool, or an incomplete copy)
    t->off = data + off; t->frames = len / 4; t->ls = be(e + 16); t->ll = be(e + 20);
    if (t->ll && (t->ls >= t->frames || t->ll > t->frames - t->ls)) t->ls = 0, t->ll = t->frames;
  }
  int r = 0;
  for (int s = 0; s < 2; s++) { int ok = 1; for (int k = 0; k < N_TUNE; k++) if (!g_trk[g_map[s][k]].frames) ok = 0; r |= ok << s; }
  return r;
}
int m360_have(int set) { return set == 1 || set == 2 ? g_have[set - 1] : set == 0; }   // 0 iPhone, 1 Stereo, 2 Arrange

static int open_file(void) { return sceIoOpen(g_path, SCE_O_RDONLY, 0); }
// Reads frames into the ring (16-bit little-endian). Returns frames read.
static uint32_t rd(int *fd, uint32_t trk, uint32_t pos, uint32_t n) {
  uint64_t t0 = sceKernelGetProcessTimeWide(); int got = -1;
  for (int k = 0; k < 2 && got <= 0; k++) {          // a handle can be lost when the console sleeps: opened again once
    if (*fd < 0) *fd = open_file();
    if (*fd >= 0 && sceIoLseek(*fd, (SceOff)g_trk[trk].off + (SceOff)pos * 4, SCE_SEEK_SET) >= 0) got = sceIoRead(*fd, g_tmp, n * 4);
    if (got <= 0) { m_err++; if (*fd >= 0) sceIoClose(*fd); *fd = -1; }
  }
  uint32_t us = sceKernelGetProcessTimeWide() - t0; m_us += us; m_reads++; if (us > m_max_us) m_max_us = us;
  if (got <= 0) return 0;
  m_bytes += got; n = got / 4;
  const uint32_t *s = (const uint32_t *)g_tmp; uint32_t *d = (uint32_t *)g_ring, w = g_w;
  for (uint32_t i = 0; i < n; i++) { uint32_t v = s[i]; d[(w + i) & (RING - 1)] = (v & 0xff00ff00u) >> 8 | (v & 0x00ff00ffu) << 8; }
  return n;
}
static void report(int trk) {
  if (!m_blocks || (!DS_VERBOSE && !m_empty && !m_err)) return;   // release: only problems
  dslog("%s music X360: track %d finished, %u blocks, %u empty; lowest buffer %u ms of %u; started in %.0f ms; %u reads, %.1f MB, %.1f ms avg, %.1f max; %u read errors",
        m_empty ? "[bandwidth-bound: memory card reads late]" : "[OK]", trk, (unsigned)m_blocks, (unsigned)m_empty, (unsigned)(m_low == ~0u ? 0 : m_low / 48), RING / 48,
        m_delay_us / 1000.0, (unsigned)m_reads, m_bytes / 1e6, m_reads ? m_us / 1000.0 / m_reads : 0.0, m_max_us / 1000.0, (unsigned)m_err);
}
static int g_fd = -1; static uint32_t s_id, s_pos; static int s_trk = -1;
static int reader_step(void) {   // returns 1 if there is more to read now
  uint32_t id = g_want_id;
  if (id != s_id) {              // another tune: the mixer does not touch the ring until ready == want
    report(s_trk);
    s_id = id; s_trk = g_want_trk; s_pos = g_want_pos; g_eof = 0; g_r = g_w = 0;
    m_empty = m_blocks = m_reads = m_max_us = m_err = 0; m_low = ~0u; m_us = m_bytes = 0; m_t0 = sceKernelGetProcessTimeWide(); m_delay_us = 0;
  }
  if (s_trk < 0 || g_eof) return 0;
  uint32_t room = RING - (g_w - g_r); if (room < CHUNK) return 0;
  const Trk *t = &g_trk[s_trk]; uint32_t end = t->ll ? t->ls + t->ll : t->frames;
  if (s_pos >= end) { if (!t->ll) { g_eof = 1; __sync_synchronize(); g_ready_id = s_id; return 0; } s_pos = t->ls; }
  uint32_t n = end - s_pos; if (n > CHUNK) n = CHUNK;
  n = rd(&g_fd, s_trk, s_pos, n);
  if (!n) { sceKernelDelayThread(20000); return 0; }
  s_pos += n; __sync_synchronize(); g_w += n;
  if (g_ready_id != s_id) { m_delay_us = sceKernelGetProcessTimeWide() - m_t0; __sync_synchronize(); g_ready_id = s_id; }
  return 1;
}
static int reader(SceSize a, void *b) {
  for (;;) { while (reader_step()) {} SceUInt to = g_want_trk < 0 ? 200000 : 20000; sceKernelWaitSema(g_sema, 1, &to); }
  return 0;
}
// ---- mixer side ----
// Called every block for the game's music unit: serial = this player, tune = the game's number, elapsed = seconds it has played.
static uint32_t c_serial; static int c_trk = -1;
static void want(int trk, uint32_t pos) { g_want_trk = trk; g_want_pos = pos; __sync_synchronize(); g_want_id++; sceKernelSignalSema(g_sema, 1); }
int m360_select(int set, uint32_t serial, int tune, double elapsed) {   // 1: this soundtrack sounds instead of the iPhone music
  int trk = (set == 1 || set == 2) && g_have[set - 1] && tune >= 0 && tune < N_TUNE ? g_map[set - 1][tune] : -1;
  if (trk != c_trk || (trk >= 0 && serial != c_serial)) {
    uint32_t pos = 0;
    if (trk >= 0 && elapsed > 0) {   // changed in the menu while the tune plays: from the same moment of the tune
      const Trk *t = &g_trk[trk]; uint64_t p = (uint64_t)(elapsed * 48000.0); uint32_t end = t->ll ? t->ls + t->ll : t->frames;
      pos = p < end ? (uint32_t)p : t->ll ? t->ls + (uint32_t)((p - t->ls) % t->ll) : end;
    }
    c_trk = trk; c_serial = serial; want(trk, pos);
  }
  return trk >= 0;
}
// Adds n frames (48 kHz stereo) to acc; gain in 1/256. Returns 0 when a tune that does not loop has ended.
int m360_mix(int32_t *acc, uint32_t n, int gain) {
  if (c_trk < 0) return 0;
  if (g_ready_id != g_want_id) return 1;     // still being read (silence for a moment)
  __sync_synchronize();
  uint32_t av = g_w - g_r, k = av < n ? av : n, r = g_r; m_blocks++;
  if (!g_eof) { if (av < m_low) m_low = av; if (k < n) m_empty++; }
  for (uint32_t i = 0; i < k; i++) {
    const int16_t *s = g_ring + ((r + i) & (RING - 1)) * 2;
    acc[i * 2] += (s[0] * gain) >> 8; acc[i * 2 + 1] += (s[1] * gain) >> 8;
  }
  __sync_synchronize(); g_r = r + k; g_last_gain = gain;
  if (g_w - g_r < RING - CHUNK) sceKernelSignalSema(g_sema, 1);
  return !(g_eof && k == av);
}
int m360_last_gain(void) { return g_last_gain; }

void m360_init(void) {
  uint8_t *h = malloc(4096); if (!h) return;
  int bits = 0;
  for (int i = 0; i < 2 && !bits; i++) {
    int fd = sceIoOpen(g_files[i], SCE_O_RDONLY, 0); if (fd < 0) continue;
    uint64_t size = sceIoLseek(fd, 0, SCE_SEEK_END); sceIoLseek(fd, 0, SCE_SEEK_SET); int n = sceIoRead(fd, h, 4096); sceIoClose(fd);
    int r = n > 0 ? parse(h, n, size) : -1;
    dslog("%s music X360: %s, %.0f MB: %s", r > 0 ? "[OK]" : "[warning]", g_files[i], size / 1e6,
          r == 3 ? "Stereo and Arrange" : r == 1 ? "Stereo" : r == 2 ? "Arrange" : r == 0 ? "no complete soundtrack (was the copy interrupted?)" : "not the music file of DoDonPachi Dai-Ou-Jou Black Label Extra");
    if (r > 0) { bits = r; g_path = g_files[i]; }
  }
  free(h);
  if (!bits) { dslog("music X360: not available, iPhone music only"); return; }
  g_ring = malloc(RING * 4); g_tmp = malloc(CHUNK * 4); g_sema = sceKernelCreateSema("m360", 0, 0, 1, NULL);
  SceUID t = g_ring && g_tmp && g_sema >= 0 ? sceKernelCreateThread("m360_reader", reader, 0x10000100, 0x4000, 0, 0x40000 /* core 2 */, NULL) : -1;
  if (t < 0) { dslog("[RAM-bound] [error] music X360: no memory or thread (%08x)", (unsigned)t); return; }
  g_have[0] = bits & 1; g_have[1] = bits >> 1; g_want_trk = -1; sceKernelStartThread(t, 0, NULL);
}
