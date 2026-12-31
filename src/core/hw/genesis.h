/*
 * Genesis hardware model for the recompiled game.
 *
 * Time is counted in 68000 cycles from the start of the current frame. A
 * frame starts where the picture ends, on line 224, so that the game's own
 * work, which all runs from the vertical interrupt, and the picture that it
 * produces belong to the same frame. One line is 480 cycles: the console's
 * 488 less the share that memory refresh takes.
 */
#ifndef GENESIS_H
#define GENESIS_H
#include "rx_types.h"

#define GEN_LINE_CYC   480u
#define GEN_LINES      262u
#define GEN_VBL_LINES  38u     /* lines 224 to 261 */

/* pad buttons, bit set = pressed */
enum { GB_UP = 1, GB_DOWN = 2, GB_LEFT = 4, GB_RIGHT = 8,
       GB_B = 16, GB_C = 32, GB_A = 64, GB_START = 128 };

extern uint8_t  g_rom[0x100000];
extern uint32_t g_rom_size;
extern uint8_t  g_ram[0x10000];
extern uint8_t  g_zram[0x2000];
extern uint8_t  g_vram[0x10000];
extern uint16_t g_cram[64];
extern uint16_t g_vsram[40];
extern uint8_t  g_vreg[32];
extern uint16_t g_pad_buttons[2];

extern uint64_t g_frame;       /* frames completed */

void gen_reset(void);

/* Complete bus, any address. */
uint32_t gen_bus_read8(uint32_t a);
uint32_t gen_bus_read16(uint32_t a);
uint32_t gen_bus_read32(uint32_t a);
void gen_bus_write8(uint32_t a, uint32_t v);
void gen_bus_write16(uint32_t a, uint32_t v);
void gen_bus_write32(uint32_t a, uint32_t v);

/* Same results with work RAM handled in place. For the constant addresses in
 * generated code, the compiler reduces these to plain loads and stores. */
#define GEN_IS_RAM(a) (((a) & 0xFFFFFF) >= 0xE00000)
static inline uint32_t gen_read8(uint32_t a)
{
    return GEN_IS_RAM(a) ? g_ram[a & 0xFFFF] : gen_bus_read8(a);
}
static inline uint32_t gen_read16(uint32_t a)
{
    if (!GEN_IS_RAM(a)) return gen_bus_read16(a);
    const uint8_t *p = g_ram + (a & 0xFFFE);
    return (uint32_t)p[0] << 8 | p[1];
}
static inline void gen_write8(uint32_t a, uint32_t v)
{
    if (GEN_IS_RAM(a)) g_ram[a & 0xFFFF] = (uint8_t)v;
    else gen_bus_write8(a, v);
}
static inline void gen_write16(uint32_t a, uint32_t v)
{
    if (!GEN_IS_RAM(a)) { gen_bus_write16(a, v); return; }
    uint8_t *p = g_ram + (a & 0xFFFE);
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}
/* The last long word of a RAM image runs into the next one, or into ROM. */
#define GEN_IS_RAM32(a) (GEN_IS_RAM(a) && ((a) & 0xFFFF) < 0xFFFE)
static inline uint32_t gen_read32(uint32_t a)
{
    if (!GEN_IS_RAM32(a)) return gen_bus_read32(a);
    const uint8_t *p = g_ram + (a & 0xFFFE);
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static inline void gen_write32(uint32_t a, uint32_t v)
{
    if (!GEN_IS_RAM32(a)) { gen_bus_write32(a, v); return; }
    uint8_t *p = g_ram + (a & 0xFFFE);
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* Called when the picture is complete. Must not touch emulated state. */
extern void (*gen_picture_cb)(void);
/* Called right after that, at the frame boundary. The host unwinds here. */
extern void (*gen_frame_cb)(void);

/* State checksum line for comparisons (memory side only). */
void gen_state_crcs(uint32_t out[4]);

/* ---- timing ---- */
/* Count down to the next event instead of comparing clocks before every
 * instruction. g_run is the number of cycles left until time g_limit. */
extern int32_t g_run;
extern uint32_t g_limit;
extern uint32_t g_line_cyc;    /* 480, or twice that without slowdown */
static inline uint32_t gen_now(void) { return g_limit - (uint32_t)g_run; }
void gen_set_turbo(int on);

/* The highest interrupt that is waiting and enabled: 0, 4 or 6. */
extern int g_irq;
/* Check for interrupts before the next instruction. */
static inline void gen_repoll(void) { g_limit = gen_now(); g_run = 0; }

/* Handle everything that is due. Returns the interrupt level that the CPU
 * must take before the next instruction, or 0. */
int gen_event(int sr_mask);

/* Fast RAM paths for generated code */
static inline uint32_t gen_ram_r16(uint32_t a) { a &= 0xFFFF; return (g_ram[a] << 8) | g_ram[(a + 1) & 0xFFFF]; }

#endif
