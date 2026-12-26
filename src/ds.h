#pragma once
// ---- Game being ported: DoDonPachi Blissful Death (DoDonPachi Dai-Ou-Jou) 1.0.8 for iOS (CAVE; executable "daioujou") ----
#define GAME_DIR      "ux0:data/daioujou"
#define GAME_EXE      "daioujou"
#define GAME_TITLE    "DoDonPachi Blissful Death"
#define GAME_VERSION  "1.0.8"
#define GAME_BUNDLE   "co.jp.cave.daioujou"
#define GAME_PACK     "packOnMemory.dat"   // main data pack
#define FUTARI_ADDRS  0
#define GAME_DS       0      // 1 = Deathsmiles-only code
// Position-independent executable: every address comes from its own rebase table, so the net for missed relocations
// (main.c) is off. It must be: the emulated 68000 addresses (0x800000, 0x900000...) look like image addresses.
#define LOWFIX_ON     0
#define LOWFIX_MIN    0xee6000u
#define DATA_START    0xee6000u
// Game addresses (1.0.8, analysis of 23-12-2026)
#define A_MSGSEND     0xed7ff0u    // stub of objc_msgSend
#define A_RAM68K      0x110c188u   // pointer to the emulated 68000 memory (16 MB, big-endian)
#define A_SCENE       0x1027ffcu   // scene number (3 = gameplay)
#define A_PLAY        0x172a148u   // pointer to the gameplay scene state; +0x14: 0 play, 1 pause, 2 quit?, 3 continue, 4 end
#define A_MOVE_X      0x1697c98u   // ship movement of this frame, 1/64 px, right positive
#define A_MOVE_Y      0x1697c9cu   // idem, up positive
#define A_LASER_TOGGLE 0x17277ecu  // byte: 0 shot (port bit 0x80), 1 laser (port bit 0x20)
#define A_LAYOUT      0x1023c9cu   // touch layout in use (4 = gameplay buttons)
#define A_LAYOUTS     0x1024090u   // table {records, count} per layout; records of 0x30 bytes, halfword +0 = enabled
#include <stdint.h>
extern uintptr_t g_base; extern uint32_t g_vmbase, g_vmsize;
void dslog(const char *fmt, ...);
void dslog_init(void);
void dslog_flush(void);
// Inline caches of the game's message call sites (objc.c ic_entry): 24 bytes per site (2,249). The game's code is 15.5 MiB
// long, so blocks placed after the 23 MiB image would be out of reach of its BLX (+-16 MiB): they go BEFORE it, in the
// same memory block, together with the trampolines of the hooked functions (pad.c).
#define IC_BLOCK 24
#define PRE_AREA_BYTES 0x10000u
#define HOOK_AREA_OFF  0xf000u
#ifndef DS_VERBOSE
#define DS_VERBOSE 0   // test builds: 1; release: 0
#endif
#ifndef PORT_RELEASE
#define PORT_RELEASE 1   // test builds: 0; release: 1 (the test_* lines of options.txt are ignored)
#endif
#define dslogv(...) do { if (DS_VERBOSE) dslog(__VA_ARGS__); } while (0)
uintptr_t resolve_import(const char *name, int is_data);
void *dummy_data(const char *name);
int load_game(const char *path, uint32_t *main_addr);
#define GAMEADDR(p) ((unsigned)((uintptr_t)(p) - g_base + g_vmbase))
#define SOFTFP __attribute__((pcs("aapcs")))
typedef struct { char name[16]; uint32_t addr, size; } GameSection;
extern GameSection g_sections[16]; extern uint32_t g_nsections;
const GameSection *game_section(const char *name);
void objc_bridge_init(void);
void objc_load_image(void);
uintptr_t objc_resolve_symbol(const char *name);
// realign_call copies up to 96 bytes above sp: threads entering the game leave stack headroom
#define STACK_PAD() volatile char _stack_pad[256]; _stack_pad[0] = 0; _stack_pad[255] = _stack_pad[0]
