// Native sprite code of DoDonPachi Blissful Death: stage 3. For now only what gl.c expects from it, and the padding that
// vita-elf-create needs between the code and the data page (about 3.7 KB, otherwise "segment 1 overlaps").
#include <stdint.h>
#include "ds.h"
volatile int g_sf_check;
void sf_report(void) {}
__attribute__((used, section(".rodata.zpad"))) static const char g_seg_pad[0x1a40] = {1};
