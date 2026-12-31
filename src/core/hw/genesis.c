/* Shared Genesis hardware model. See genesis.h. */
#include "rx_types.h"
#include "genesis.h"
#include "sound.h"
#include "../game.h"
#include "../state.h"

uint8_t  g_rom[0x100000];
uint32_t g_rom_size;
uint8_t  g_ram[0x10000];
uint8_t  g_zram[0x2000];
uint8_t  g_vram[0x10000];
uint16_t g_cram[64], g_vsram[40];
uint8_t  g_vreg[32];
uint16_t g_pad_buttons[2];

uint64_t g_frame;
uint32_t g_limit, g_line_cyc = GEN_LINE_CYC;
int32_t g_run;
int g_irq;
void (*gen_picture_cb)(void);
void (*gen_frame_cb)(void);

/* What the next event is, and when. */
enum { AtVint, AtReload, AtTop, AtLines };
static int phase;
static uint32_t next_event;
static uint32_t hint_line;     /* line that raises the next horizontal interrupt */
static int in_vblank, vint, hint;
static int turbo;
static uint32_t busy_until;   /* a fill or copy inside the video chip is running */

/* Values at the top of the picture, and changes made since. */
static uint8_t top_reg[32];
static uint16_t top_cram[64], top_vsram[40];
static BLRaster raster[BL_RASTERS];
static unsigned rasters;
static uint8_t sat[640];

static int ctl_pending;
static uint32_t vaddr;
static int vcode;
static int dma_fill_pending;
static uint8_t pad_ctrl[2], pad_data[2];

/* Producer-only change tracking. Each retained snapshot has its own
 * versions, so the consumer may hold one across any number of VBlanks.
 * Never reset the sequence on cartridge changes. After exhausting 32-bit
 * versions, use ordinary full copies until the process exits. */
static uint32_t sequence = 1, revision, pages[256];

static void next_version(void)
{
    if (sequence && !++sequence) revision = 0;
}

static inline void write_vram(uint32_t a, uint8_t value)
{
    a &= 0xffff;
    if (g_vram[a] == value) return;
    g_vram[a] = value;
    pages[a >> 8] = revision = sequence;
}

/* The video chip latches the first half of each sprite entry when it is
 * written inside the current table. The final stage swaps tables halfway down
 * the screen and relies on it. */
static inline void vram_byte(uint32_t a, uint8_t value)
{
    a &= 0xffff;
    uint32_t i = a - ((g_vreg[5] & ((g_vreg[12] & 1) ? 0x7Eu : 0x7Fu)) << 9);
    if (i < sizeof sat && !(i & 4)) sat[i] = value;
    write_vram(a, value);
}

static void snapshot_vram(BLFrame *f)
{
    if (revision && f->revision == revision) return;
    if (!f->revision || !revision) {
        memcpy(f->vram, g_vram, sizeof g_vram);
        memcpy(f->pages, pages, sizeof pages);
    } else {
        /* Coalesce adjacent pages for large uploads and wrap at 64 KiB. */
        unsigned i=0;
        while (i<256) {
            if (f->pages[i]==pages[i]) { ++i; continue; }
            unsigned first=i;
            do { f->pages[i]=pages[i]; ++i; } while (i<256 && f->pages[i]!=pages[i]);
            memcpy(f->vram+first*256, g_vram+first*256, (i-first)*256);
        }
    }
    f->revision = revision;
}

void bl_snapshot(BLFrame *f)
{
    snapshot_vram(f);
    memcpy(f->reg, top_reg, sizeof top_reg);
    memcpy(f->cram, top_cram, sizeof top_cram);
    memcpy(f->vsram, top_vsram, sizeof top_vsram);
    memcpy(f->sat, sat, sizeof sat);
    f->rasters = rasters;
    memcpy(f->raster, raster, rasters * sizeof *raster);
}

static void save_top(void)
{
    memcpy(top_reg, g_vreg, sizeof top_reg);
    memcpy(top_cram, g_cram, sizeof top_cram);
    memcpy(top_vsram, g_vsram, sizeof top_vsram);
    rasters = 0;
}

void gen_set_turbo(int on) { turbo = on; }

/* Interrupt line start times count from line 224. */
static uint32_t line_time(uint32_t line) { return line * g_line_cyc; }

static void start_frame(void)
{
    g_line_cyc = turbo ? 2 * GEN_LINE_CYC : GEN_LINE_CYC;
    phase = AtVint;
    /* The interrupt trails the status flag by 788 of the line's 3420 clocks. */
    next_event = g_line_cyc * 788 / 3420;
    in_vblank = 1;
}

static void find_irq(void)
{
    g_irq = vint && (g_vreg[1] & 0x20) ? 6 : hint && (g_vreg[0] & 0x10) ? 4 : 0;
}

void gen_reset(void)
{
    memset(g_ram, 0, sizeof g_ram);
    memset(g_vram, 0, sizeof g_vram);
    next_version();
    revision = sequence;
    for (unsigned i=0;i<256;++i) pages[i]=revision;
    memset(g_cram, 0, sizeof g_cram);
    memset(g_vsram, 0, sizeof g_vsram);
    memset(g_vreg, 0, sizeof g_vreg);
    memset(sat, 0, sizeof sat);
    g_frame = 0;
    vint = hint = g_irq = 0;
    busy_until = 0;
    start_frame();
    save_top();
    g_limit = next_event;
    g_run = (int32_t)next_event;
    ctl_pending = dma_fill_pending = vcode = 0;
    vaddr = 0;
    memset(pad_ctrl,0,sizeof pad_ctrl);
    memset(pad_data,0,sizeof pad_data);
    memset(g_zram,0,sizeof g_zram);
    memset(g_pad_buttons,0,sizeof g_pad_buttons);
    snd_reset();
}

static uint32_t next_line_event(void)
{
    return line_time(hint_line < 224 ? GEN_VBL_LINES + hint_line : GEN_LINES);
}

int gen_event(int sr_mask)
{
    uint32_t now = gen_now();
    while (now >= next_event) {
        switch (phase) {
        case AtVint:
            vint = 1;
            g_limit = now; g_run = 0;
            snd_vblank();
            phase = AtReload;
            next_event = line_time(GEN_VBL_LINES - 1);
            break;
        case AtReload:
            in_vblank = 0;
            hint_line = g_vreg[10];
            phase = AtTop;
            next_event = line_time(GEN_VBL_LINES);
            break;
        case AtTop:
            save_top();
            phase = AtLines;
            next_event = next_line_event();
            break;
        default:
            if (hint_line <= 224) hint = 1;
            if (hint_line < 224) {
                hint_line += 1u + g_vreg[10];
                next_event = next_line_event();
                break;
            }
            if (gen_picture_cb) gen_picture_cb();
            next_version();
            ++g_frame;
            snd_frame();
            now -= line_time(GEN_LINES);
            busy_until = busy_until > line_time(GEN_LINES) ? busy_until - line_time(GEN_LINES) : 0;
            /* A long transfer can end well into the next frame. Keep that
             * time in proportion if the speed changes here. */
            {
                const uint32_t before = g_line_cyc;
                start_frame();
                if (g_line_cyc > before) now *= 2;
                else if (g_line_cyc < before) now /= 2;
            }
            find_irq();
            g_limit = next_event;
            g_run = (int32_t)(next_event - now);
            if (gen_frame_cb) gen_frame_cb();
            return 0;
        }
    }
    find_irq();
    g_limit = next_event;
    g_run = (int32_t)(next_event - now);
    if (g_irq <= sr_mask) return 0;
    const int level = g_irq;
    if (level == 6) vint = 0; else hint = 0;
    find_irq();
    return level;
}

/* Record a change for the first line that can show it. The start of a line's
 * time is its horizontal blank, so an early change still makes that line. */
static void changed(int kind, unsigned index, unsigned value)
{
    if (phase != AtLines) return;
    /* The clock already includes the instruction that is writing. */
    uint32_t at = gen_now() - 20 - line_time(GEN_VBL_LINES);
    if ((int32_t)at < 0) at = 0;
    uint32_t line = at / g_line_cyc;
    if ((at - line * g_line_cyc) * 3420 > 860 * g_line_cyc) ++line;
    if (line >= 224 || rasters >= BL_RASTERS) return;
    BLRaster *r = &raster[rasters++];
    r->line = (uint8_t)line;
    r->kind = (uint8_t)kind;
    r->index = (uint8_t)index;
    r->spare = 0;
    r->value = value;
}

/* ---------------- VDP ---------------- */
/* Time to move a number of bytes into video memory. The chip accepts far more
 * per line while it isn't drawing. Color and scroll memory take whole words. */
static uint32_t dma_time(uint32_t left)
{
    const int h40 = g_vreg[12] & 1;
    const uint32_t blank = h40 ? 204 : 166, active = h40 ? 18 : 16;
    const uint32_t frame = line_time(GEN_LINES), end = line_time(GEN_VBL_LINES - 1);
    uint32_t now = gen_now(), start = now, base = 0;
    if (!(g_vreg[1] & 0x40)) return left * g_line_cyc / blank;
    while (left) {
        const int fast = now - base < end;
        const uint32_t rate = fast ? blank : active;
        const uint32_t until = base + (fast ? end : frame);
        const uint32_t room = (until - now) * rate / g_line_cyc;
        if (left <= room) { now += left * g_line_cyc / rate; break; }
        left -= room;
        now = until;
        if (!fast) base += frame;
    }
    return now - start;
}

static void vdp_write_data(uint16_t v)
{
    /* Any data-port access ends a half-written control command, so a lone
     * first control word can be used to set the low address bits. EA's
     * intro code relies on this. */
    ctl_pending = 0;
    if (dma_fill_pending) {
        uint32_t len = g_vreg[19] | (g_vreg[20] << 8);
        if (!len) len = 0x10000;
        busy_until = gen_now() + dma_time(len);
        vram_byte(vaddr, (uint8_t)v);
        while (len--) {
            vram_byte(vaddr ^ 1, (uint8_t)(v >> 8));
            vaddr += g_vreg[15];
        }
        dma_fill_pending = 0;
        return;
    }
    switch (vcode & 0xF) {
    case 1:
        vram_byte(vaddr, (uint8_t)(v >> 8));
        vram_byte(vaddr ^ 1, (uint8_t)v);
        break;
    case 3:
        if (g_cram[(vaddr >> 1) & 63] == v) break;
        g_cram[(vaddr >> 1) & 63] = v;
        changed(BL_CRAM, (vaddr >> 1) & 63, v);
        break;
    case 5:
        if (((vaddr >> 1) & 63) >= 40 || g_vsram[(vaddr >> 1) & 63] == v) break;
        g_vsram[(vaddr >> 1) & 63] = v;
        changed(BL_VSRAM, (vaddr >> 1) & 63, v);
        break;
    }
    vaddr += g_vreg[15];
}

static uint16_t vdp_read_data(void)
{
    uint16_t v = 0;
    ctl_pending = 0;
    switch (vcode & 0xF) {
    case 0: v = (g_vram[vaddr & 0xFFFE] << 8) | g_vram[(vaddr & 0xFFFE) + 1]; break;
    case 8: v = g_cram[(vaddr >> 1) & 63]; break;
    case 4: v = g_vsram[((vaddr >> 1) & 63) % 40]; break;
    }
    vaddr += g_vreg[15];
    return v;
}

static void vdp_do_dma(void)
{
    if (!(g_vreg[1] & 0x10)) return;
    uint32_t len = g_vreg[19] | (g_vreg[20] << 8);
    if (!len) len = 0x10000;
    int mode = g_vreg[23] >> 6;
    if (mode < 2) {
        g_run -= (int32_t)dma_time((vcode & 0xF) == 1 ? len * 2 : len);
        uint32_t src = ((g_vreg[21] | (g_vreg[22] << 8) | ((g_vreg[23] & 0x7F) << 16)) << 1);
        while (len--) {
            vdp_write_data((uint16_t)gen_read16(src));
            src = (src & 0xFE0000) | ((src + 2) & 0x1FFFF);
        }
    } else if (mode == 2) {
        dma_fill_pending = 1;
    } else {
        uint32_t src = g_vreg[21] | (g_vreg[22] << 8);
        busy_until = gen_now() + dma_time(len * 2);
        while (len--) {
            vram_byte(vaddr, g_vram[src & 0xFFFF]);
            src++;
            vaddr += g_vreg[15];
        }
    }
}

static void vdp_write_ctl(uint16_t v)
{
    if (!ctl_pending) {
        if ((v & 0xC000) == 0x8000) {
            const unsigned r = (v >> 8) & 0x1F;
            vcode = 0;
            if (g_vreg[r] == (v & 0xFF)) return;
            g_vreg[r] = v & 0xFF;
            /* Address step, interrupt and transfer registers never show. */
            if (r != 0 && r != 10 && r != 15 && r < 19) changed(BL_REG, r, v & 0xFF);
            if (r < 2) { find_irq(); if (g_irq) gen_repoll(); }
            return;
        }
        ctl_pending = 1;
        vaddr = (vaddr & 0xC000) | (v & 0x3FFF);
        vcode = (vcode & 0x3C) | (v >> 14);
        return;
    }
    ctl_pending = 0;
    vaddr = (vaddr & 0x3FFF) | ((v & 3) << 14);
    vcode = (vcode & 3) | ((v >> 2) & 0x3C);
    if (vcode & 0x20) vdp_do_dma();
}

static uint16_t vdp_status(void)
{
    uint16_t s = 0x3400 | 0x0200;
    if (in_vblank || !(g_vreg[1] & 0x40)) s |= 0x0008;
    if (vint) s |= 0x0080;
    if (gen_now() < busy_until) s |= 0x0002;
    if (gen_now() % g_line_cyc * 3420 < 860 * g_line_cyc) s |= 0x0004;
    ctl_pending = 0;
    return s;
}

static uint16_t vdp_hv(void)
{
    const uint32_t now = gen_now(), n = now / g_line_cyc;
    uint32_t line = (n + 224) % GEN_LINES;
    uint32_t h, step = (now - n * g_line_cyc);
    if (line > 0xEA) line -= 6;
    /* A line's time starts where the horizontal count reaches $A5 or $85. */
    if (g_vreg[12] & 1) {
        h = 0xA5 + step * 210 / g_line_cyc;
        if (h > 0xB6) h += 0xE4 - 0xB7;
    } else {
        h = 0x85 + step * 171 / g_line_cyc;
        if (h > 0x93) h += 0xE9 - 0x94;
    }
    return (uint16_t)((line & 0xFF) << 8 | (h & 0xFF));
}

/* ---------------- pads ---------------- */
static uint8_t pad_read(int p)
{
    uint16_t b = g_pad_buttons[p];
    uint8_t v;
    if (pad_data[p] & 0x40) {
        v = 0x7F;
        if (b & GB_UP) v &= ~0x01;
        if (b & GB_DOWN) v &= ~0x02;
        if (b & GB_LEFT) v &= ~0x04;
        if (b & GB_RIGHT) v &= ~0x08;
        if (b & GB_B) v &= ~0x10;
        if (b & GB_C) v &= ~0x20;
    } else {
        v = 0x33;
        if (b & GB_UP) v &= ~0x01;
        if (b & GB_DOWN) v &= ~0x02;
        if (b & GB_A) v &= ~0x10;
        if (b & GB_START) v &= ~0x20;
    }
    return (v & ~pad_ctrl[p]) | (pad_data[p] & pad_ctrl[p]) | 0x80;
}

/* ---------------- bus ---------------- */
uint32_t gen_bus_read8(uint32_t a)
{
    a &= 0xFFFFFF;
    if (a < 0x400000) return a < g_rom_size ? g_rom[a] : 0xFF;
    if (a >= 0xE00000) return g_ram[a & 0xFFFF];
    if (a >= 0xA00000 && a < 0xA10000) return snd_68k_read8(a);
    switch (a) {
    case 0xA10001: return 0xA0;
    case 0xA10003: return pad_read(0);
    case 0xA10005: return pad_read(1);
    case 0xA10007: return 0xFF;
    case 0xA10009: return pad_ctrl[0];
    case 0xA1000B: return pad_ctrl[1];
    case 0xA1000D: return 0;
    case 0xA11100: return snd_bus_granted() ? 0 : 1;
    case 0xA11101: return 0;
    }
    if (a >= 0xC00000 && a < 0xC00020) {
        uint16_t v = 0xFFFF;
        switch (a & 0x1E) {
        case 0x00: case 0x02: v = vdp_read_data(); break;
        case 0x04: case 0x06: v = vdp_status(); break;
        case 0x08: case 0x0A: v = vdp_hv(); break;
        }
        return (a & 1) ? (v & 0xFF) : (v >> 8);
    }
    return 0xFF;
}

uint32_t gen_bus_read16(uint32_t a)
{
    a &= 0xFFFFFE;
    if (a < 0x400000) return a + 1 < g_rom_size ? (g_rom[a] << 8) | g_rom[a + 1] : 0xFFFF;
    if (a >= 0xE00000) return (g_ram[a & 0xFFFF] << 8) | g_ram[(a + 1) & 0xFFFF];
    if (a >= 0xC00000 && a < 0xC00020) {
        switch (a & 0x1E) {
        case 0x00: case 0x02: return vdp_read_data();
        case 0x04: case 0x06: return vdp_status();
        case 0x08: case 0x0A: return vdp_hv();
        }
        return 0xFFFF;
    }
    if (a == 0xA11100) return snd_bus_granted() ? 0x0000 : 0x0100;
    return (gen_read8(a) << 8) | gen_read8(a + 1);
}

uint32_t gen_bus_read32(uint32_t a)
{
    uint32_t hi = gen_read16(a);
    return (hi << 16) | gen_read16(a + 2);
}

void gen_bus_write8(uint32_t a, uint32_t v)
{
    a &= 0xFFFFFF; v &= 0xFF;
    if (a >= 0xE00000) { g_ram[a & 0xFFFF] = (uint8_t)v; return; }
    if (a >= 0xA00000 && a < 0xA10000) { snd_68k_write8(a, (uint8_t)v); return; }
    switch (a) {
    case 0xA10003: pad_data[0] = (uint8_t)v; return;
    case 0xA10005: pad_data[1] = (uint8_t)v; return;
    case 0xA10009: pad_ctrl[0] = (uint8_t)v; return;
    case 0xA1000B: pad_ctrl[1] = (uint8_t)v; return;
    case 0xA11100: snd_set_busreq(v & 1); return;
    case 0xA11200: snd_set_reset(!(v & 1)); return;
    }
    if (a >= 0xC00010 && a < 0xC00018) { if (a & 1) snd_psg_write((uint8_t)v); return; }
    if (a >= 0xC00000 && a < 0xC00020) {
        uint16_t w = (uint16_t)((v << 8) | v);
        if ((a & 0x1E) < 4) vdp_write_data(w);
        else if ((a & 0x1E) < 8) vdp_write_ctl(w);
    }
}

void gen_bus_write16(uint32_t a, uint32_t v)
{
    a &= 0xFFFFFE; v &= 0xFFFF;
    if (a >= 0xE00000) { g_ram[a & 0xFFFF] = (uint8_t)(v >> 8); g_ram[(a + 1) & 0xFFFF] = (uint8_t)v; return; }
    if (a >= 0xC00010 && a < 0xC00018) { snd_psg_write((uint8_t)v); return; }
    if (a >= 0xC00000 && a < 0xC00020) {
        if ((a & 0x1E) < 4) vdp_write_data((uint16_t)v);
        else if ((a & 0x1E) < 8) vdp_write_ctl((uint16_t)v);
        return;
    }
    if (a == 0xA11100) { snd_set_busreq((v >> 8) & 1); return; }
    if (a == 0xA11200) { snd_set_reset(!((v >> 8) & 1)); return; }
    gen_write8(a, v >> 8);
    gen_write8(a + 1, v);
}

void gen_bus_write32(uint32_t a, uint32_t v)
{
    gen_write16(a, v >> 16);
    gen_write16(a + 2, v);
}

static uint32_t crc32(uint32_t c, const void *p, size_t n)
{
    const uint8_t *b = p;
    c = ~c;
    while (n--) {
        c ^= *b++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1));
    }
    return ~c;
}

void gen_state_crcs(uint32_t out[4])
{
    out[0] = crc32(0, g_ram, sizeof g_ram);
    out[1] = crc32(0, g_vram, sizeof g_vram);
    uint32_t c = crc32(0, g_cram, sizeof g_cram);
    c = crc32(c, g_vsram, sizeof g_vsram);
    out[2] = crc32(c, g_vreg, sizeof g_vreg);
    out[3] = crc32(0, g_zram, sizeof g_zram);
}

void gen_state(State *s)
{
    STATE(s, g_ram); STATE(s, g_zram); STATE(s, g_vram);
    STATE(s, g_cram); STATE(s, g_vsram); STATE(s, g_vreg);
    STATE(s, sat);
    STATE(s, g_frame); STATE(s, g_limit); STATE(s, g_line_cyc); STATE(s, g_run);
    STATE(s, phase); STATE(s, next_event); STATE(s, hint_line);
    STATE(s, in_vblank); STATE(s, vint); STATE(s, hint);
    STATE(s, busy_until);
    STATE(s, ctl_pending); STATE(s, vaddr); STATE(s, vcode); STATE(s, dma_fill_pending);
    STATE(s, pad_ctrl); STATE(s, pad_data);
    if (!s->load) return;
    if (g_line_cyc != GEN_LINE_CYC && g_line_cyc != 2 * GEN_LINE_CYC) s->bad = 1;
    if (phase != AtVint) s->bad = 1;
    find_irq();
    /* Every snapshot that is still in use is out of date now. */
    next_version();
    revision = sequence;
    for (unsigned i = 0; i < 256; ++i) pages[i] = revision;
    save_top();
}
