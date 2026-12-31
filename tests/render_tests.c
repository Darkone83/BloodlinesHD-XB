/* Draw small synthetic pictures and check the rules that this game needs. */
#include "game.h"
#include "hw/vdp_render.h"
#include "rx_types.h"
#include <assert.h>
#include <stdio.h>
uint8_t g_vreg[32];
static BLFrame f;
static unsigned fb[BL_PITCH * 256];
#define AT(x, y) fb[(y) * BL_PITCH + (x)]
static void word(unsigned a, unsigned v) { f.vram[a] = (uint8_t)(v >> 8); f.vram[a + 1] = (uint8_t)v; }
static void tile(unsigned n, unsigned color) { memset(f.vram + n * 32, (int)(color * 17), 32); }
static void sprite(unsigned table, int i, int x, int y, unsigned attr, int link)
{
    word(table + i * 8, (unsigned)(y + 128)); word(table + i * 8 + 2, (unsigned)link);
    word(table + i * 8 + 4, attr); word(table + i * 8 + 6, (unsigned)(x + 128));
}
static void change(int line, int kind, int index, unsigned value)
{
    BLRaster *r = &f.raster[f.rasters++];
    r->line = (unsigned char)line; r->kind = (unsigned char)kind; r->index = (unsigned char)index; r->value = value;
}
static void blank(void)
{
    memset(&f, 0, sizeof f);
    f.width = 320;
    f.reg[1] = 0x44; f.reg[2] = 0x30; f.reg[3] = 0x2C; f.reg[4] = 7; f.reg[5] = 0x54;
    f.reg[12] = 0x81; f.reg[13] = 0x2B; f.reg[16] = 0x11;
    for (int i = 0; i < 64; ++i) f.cram[i] = (unsigned short)((i & 7) << 1 | (i >> 3) << 5);
    for (unsigned n = 1; n < 16; ++n) tile(n, n);
}
static void fill(unsigned base, unsigned cell) { for (int i = 0; i < 4096; ++i) word(base + i * 2, cell); }
int main(void)
{
    const uint32_t *no = 0; (void)no;
    /* The window covers the top 32 lines and ignores scrolling. */
    blank();
    fill(0xC000, 1); fill(0xE000, 2);
    for (int i = 0; i < 64 * 4; ++i) word(0xB000 + i * 2, 3);
    f.reg[18] = 4;
    f.vsram[0] = 100;
    bl_render(&f, fb);
    assert(AT(0, 31) == vdp_color(f.cram[3]) && AT(319, 0) == AT(0, 31));
    assert(AT(0, 32) == vdp_color(f.cram[1]) && AT(319, 223) == AT(0, 32));
    /* A color change shows from its own line down. */
    change(150, BL_CRAM, 1, 0xEEE);
    bl_render(&f, fb);
    assert(AT(7, 149) == vdp_color(f.cram[1]) && AT(7, 150) == vdp_color(0xEEE));
    /* So does scrolling, including to a different row of the map. */
    blank();
    fill(0xE000, 2);
    for (int i = 0; i < 64; ++i) word(0xC000 + (40 * 64 + i) * 2, 5);
    change(100, BL_VSRAM, 0, 320 - 100);
    bl_render(&f, fb);
    assert(AT(9, 99) == vdp_color(f.cram[2]) && AT(9, 100) == vdp_color(f.cram[5]));
    assert(AT(9, 107) == vdp_color(f.cram[5]) && AT(9, 108) == vdp_color(f.cram[2]));
    /* Hiding the display shows the backdrop. */
    change(120, BL_REG, 1, 0x04);
    change(130, BL_REG, 1, 0x44);
    f.reg[7] = 9;
    bl_render(&f, fb);
    assert(AT(3, 120) == vdp_color(f.cram[9]) && AT(3, 130) == vdp_color(f.cram[2]));
    /* A new sprite table supplies positions across and patterns one line
     * later. Heights and links still come from the chip's own copy. */
    blank();
    sprite(0xA800, 0, 40, 50, 4, 1); sprite(0xA800, 1, 40, 150, 4, 0);
    memcpy(f.sat, f.vram + 0xA800, sizeof f.sat);
    sprite(0x9C00, 0, 60, 0, 6, 0); sprite(0x9C00, 1, 60, 0, 6, 0);
    change(100, BL_REG, 5, 0x4E);
    bl_render(&f, fb);
    assert(AT(40, 50) == vdp_color(f.cram[4]) && AT(60, 50) == vdp_color(f.cram[0]));
    assert(AT(60, 150) == vdp_color(f.cram[6]) && AT(40, 150) == vdp_color(f.cram[0]));
    /* Shadows: low priority darkens, a transparent high priority cell does
     * not, and colors 62 and 63 of a sprite work on what is behind them. */
    blank();
    f.reg[12] |= 8;
    fill(0xE000, 2);
    for (int i = 0; i < 4096; ++i) word(0xC000 + i * 2, (i & 1) ? 0x8000 : 0);
    bl_render(&f, fb);
    assert(AT(8, 0) == vdp_color(f.cram[2]) && AT(0, 0) != AT(8, 0));
    const unsigned dark = AT(0, 0);
    sprite(0xA800, 0, 0, 0, 0x6000 | 14, 1); sprite(0xA800, 1, 8, 0, 0x6000 | 15, 0);
    memcpy(f.sat, f.vram + 0xA800, sizeof f.sat);
    bl_render(&f, fb);
    assert(AT(0, 0) == vdp_color(f.cram[2]) && AT(8, 0) == dark);
    /* Tilting backgrounds scroll every 16 pixel column on its own. */
    blank();
    f.reg[11] = 4;
    fill(0xE000, 2);
    for (int i = 0; i < 64; ++i) word(0xC000 + (10 * 64 + i) * 2, 5);
    f.vsram[2 * 3] = 80;
    bl_render(&f, fb);
    assert(AT(48, 0) == vdp_color(f.cram[5]) && AT(63, 7) == AT(48, 0));
    assert(AT(47, 0) == vdp_color(f.cram[2]) && AT(64, 0) == AT(47, 0));
    puts("Window, mid-screen changes, sprite table, shadows and tilt passed");
    return 0;
}
