/* RXDK host boundary. See licenses/strike-MIT.txt. */
#include "rx_types.h"
#include "game.h"
#include "tick_trace.h"
#include "runtime/cpu.h"
#include "hw/genesis.h"
#include "hw/sound.h"
#include "hw/vdp_render.h"
#include "sxp.h"
#include "state.h"

extern recomp_fn bl_recomp_lookup(uint32_t pc);
static unsigned *target;
static BLFrame *capture, own;
static unsigned width;
static int ready;
static int16_t raw[2 * 962];

/* The sound driver's own entry points. Every call returns to an instruction
 * that branches to itself, which the port turns into an idle CPU. */
enum { Rest=0x202, DriverReset=0xD3018, DriverLoad=0xD3012, DriverPlay=0xD3000, DriverTick=0xD300C };
static unsigned song, song_step;

unsigned char *bl_image(void) { return g_rom; }
unsigned bl_fault_pc(void) { return cpu_error_pc; }
void bl_turbo(int on) { gen_set_turbo(on); }

static void picture(void)
{
#if BL_CORE_TIMING
    unsigned begin = bl_trace ? bl_trace->now() : 0;
#endif
    BLFrame *f = capture ? capture : target ? &own : 0;
    if (f) {
        bl_snapshot(f);
        f->width = (f->reg[12] & 0x81) ? 320 : 256;
        width = f->width;
        if (target) bl_render(f, target);
    } else width = vdp_display_width();
#if BL_CORE_TIMING
    if (bl_trace) bl_trace->snapshotMs += bl_trace->now() - begin;
#endif
}

void bl_unload(void)
{
    ready = 0;
    target = 0;
    cpu_lookup = 0;
    gen_frame_cb = gen_picture_cb = 0;
    g_rom_size = 0;
    cpu_error_pc = 0;
    memset(g_rom, 0, sizeof g_rom);
}

static void driver(uint32_t pc)
{
    PUSH32(Rest);
    R.pc = pc;
}

/* The game runs the driver once per vertical interrupt. Here, one call starts
 * at the top of each frame, as soon as the last one returned. */
static void next_call(void)
{
    if (R.pc != Rest) return;
    switch (song_step) {
    case 0: driver(DriverReset); break;
    case 1: driver(DriverLoad); break;
    case 2: driver(DriverTick); break;
    case 3: R.d[0] = song; driver(DriverPlay); break;
    default: driver(DriverTick); return;
    }
    ++song_step;
}

int bl_music(unsigned id)
{
    if (!bl_launch()) return 0;
    song = id;
    song_step = 0;
    R.a[7] = 0xFFFFFE00;
    R.pc = Rest;
    /* The chips click when they reset. Leave that out. */
    for (int i = 0; i < 3; ++i) {
        if (!bl_step(0, 0)) return 0;
        snd_read(raw + 2, 960);
    }
    raw[0] = raw[1] = 0;
    return 1;
}

int bl_launch(void)
{
    ready = 0;
    song = 0;
    g_rom_size = 0;
    cpu_lookup = 0;
    if (sp_identify(g_rom, BL_BYTES) != 0) return 0;
    g_rom_size = BL_BYTES;
    cpu_lookup = bl_recomp_lookup;
    gen_frame_cb = cpu_frame_yield;
    gen_picture_cb = picture;
    raw[0] = raw[1] = 0;
    snd_set_levels(200, 200);   /* The music peaks near 60% of full scale. */
    gen_reset();
    cpu_reset();
    ready = 1;
    return 1;
}

unsigned bl_step(unsigned buttons, unsigned *surface)
{
    if (!ready) return 0;
    target = surface;
    width = 0;
    g_pad_buttons[0] = (uint16_t)(buttons & 255);
    if (song) next_call();
    cpu_run_frame();
    target = 0;
    if (cpu_error) ready = 0;
    return ready ? width : 0;
}

unsigned bl_capture(unsigned buttons, BLFrame *frame)
{
    capture = frame;
    unsigned w = bl_step(buttons, 0);
    capture = 0;
    return w;
}

void bl_audio(short *dst)
{
    /* 888 to 890 native pairs per frame. Keep the last pair across
     * boundaries and interpolate at the console's 48 kHz clock. */
    const int n = snd_read(raw + 2, 960);
    int phase = 0;
    if (n == 0) { memset(dst, 0, BL_SAMPLES * 4); return; }
    for (int i = 0; i < BL_SAMPLES; ++i) {
        const int k = (phase / BL_SAMPLES) * 2;
        const int f = phase % BL_SAMPLES;
        for (int c = 0; c < 2; ++c)
            *dst++ = (short)((raw[k+c]*(BL_SAMPLES-f) + raw[k+c+2]*f) / BL_SAMPLES);
        phase += n;
    }
    raw[0] = raw[2*n];
    raw[1] = raw[2*n+1];
}

/* ---- save states ---- */
static void machine(State *s)
{
    cpu_state(s);
    gen_state(s);
    snd_state(s);
    state_bytes(s, raw, 4);
}

unsigned bl_save_state(unsigned char *out)
{
    if (!ready || song) return 0;
    State s = { out, 0, BL_STATE_BYTES, 0, 0 };
    machine(&s);
    return s.bad ? 0 : s.at;
}

int bl_load_state(const unsigned char *in, unsigned size)
{
    if (!ready || song) return 0;
    /* The size is fixed, so a different one belongs to another version. */
    static unsigned char probe[BL_STATE_BYTES];
    if (size != bl_save_state(probe)) return 0;
    State s = { (unsigned char *)in, 0, size, 1, 0 };
    machine(&s);
    if (!s.bad) return 1;
    s.p = probe; s.at = 0; s.bad = 0;
    machine(&s);
    return 0;
}

int bl_place(BLPlace *p)
{
    /* Mode 9 is play. The table gives stage and section in one byte. */
    if (!ready || song || gen_ram_r16(0x9002) != 9) return 0;
    const unsigned at = 0xC000 + (gen_ram_r16(0x9122) & 0x3F);
    p->stage = (unsigned char)((g_rom[at] >> 4) + 1);
    p->section = (unsigned char)((g_rom[at] & 15) + 1);
    p->eric = gen_ram_r16(0xFB08) != 0;
    return 1;
}
