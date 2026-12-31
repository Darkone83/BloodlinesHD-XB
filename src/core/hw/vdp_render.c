/* Software renderer for one captured picture. See vdp_render.h. */
#include "rx_types.h"
#include "genesis.h"
#include "vdp_render.h"
#include "../game.h"

/* Measured Genesis DAC output levels for the 3-bit color channels, plus the
 * shadow and highlight levels. */
static const uint8_t lv_norm[8] = { 0, 52, 87, 116, 144, 172, 206, 255 };
static const uint8_t lv_shad[8] = { 0, 29, 52, 70, 87, 101, 116, 130 };
static const uint8_t lv_high[8] = { 130, 144, 158, 172, 187, 206, 228, 255 };

int vdp_sprite_limit;

static uint32_t mkcol(uint16_t c, const uint8_t *lv)
{
    return 0xFF000000u | (uint32_t)lv[(c >> 1) & 7] << 16 | (uint32_t)lv[(c >> 5) & 7] << 8 | lv[(c >> 9) & 7];
}
uint32_t vdp_color(uint16_t c) { return mkcol(c, lv_norm); }
int vdp_display_width(void) { return (g_vreg[12] & 0x81) ? 320 : 256; }

/* Registers as they stand on the line being drawn. Render thread only. */
typedef struct {
    const uint8_t *vram, *sat;
    const uint32_t *pages;
    uint8_t reg[32];
    uint16_t cram[64], vsram[40];
} View;
static View view;

static inline unsigned vw(const View *v, unsigned a) { a &= 0xFFFE; return (unsigned)v->vram[a] << 8 | v->vram[a + 1]; }

/* A plane pixel holds priority in bit 7, palette in bits 4 and 5, and the
 * color in bits 0 to 3. A transparent pixel keeps only its priority, which
 * still lifts the shadow behind it. */
static inline uint8_t ink(unsigned i, unsigned flags) { return (uint8_t)(i ? flags | i : flags & 128); }
static inline unsigned attrs(unsigned t) { return ((t >> 9) & 0x30) | ((t >> 8) & 0x80); }

/* One row of a pattern, all eight pixels. */
static void decode_row(const View *v, uint8_t *dst, unsigned t, unsigned y)
{
    if (t & 0x1000) y ^= 7;
    const uint8_t *p = v->vram + (t & 0x7FF) * 32 + y * 4;
    const unsigned a = attrs(t);
    int j;
    if (t & 0x800) {
        for (j = 0; j < 4; ++j) {
            const unsigned b = p[3 - j];
            dst[2*j] = ink(b & 15, a);
            dst[2*j+1] = ink(b >> 4, a);
        }
    } else {
        for (j = 0; j < 4; ++j) {
            const unsigned b = p[j];
            dst[2*j] = ink(b >> 4, a);
            dst[2*j+1] = ink(b & 15, a);
        }
    }
}

/* ---- planes ----
 * Cache decoded pixels, so that palette and scroll changes never decode a
 * tile again. Compare against the snapshot being displayed, because a later
 * snapshot can have replaced any number of game states in between. */
typedef struct {
    uint8_t pixels[512*512];
    uint16_t entry[4096];
    uint32_t stamp[4096];
} PlaneCache;
static PlaneCache cache[2];
static uint8_t mirror[65536];
static uint32_t changed[2048];
static uint32_t epoch, seen[256];
static int cache_stride;

/* merge gives the front pixel of two, counting only opaque ones. shaded adds
 * bit 6 where either pixel has priority, which cancels the shadow. */
static uint8_t merge[65536], shaded[65536];

static void build_tables(void)
{
    for (unsigned a = 0; a < 256; ++a) for (unsigned b = 0; b < 256; ++b) {
        const int front = (a & 15) && ((a & 128) || !((b & 128) && (b & 15)));
        const unsigned p = front ? a : (b & 15) ? b : 0;
        merge[a << 8 | b] = (uint8_t)p;
        shaded[a << 8 | b] = (uint8_t)((p & 63) | (((a | b) & 128) >> 1));
    }
}

static void prepare_cache(const View *v, int stride)
{
    if (!epoch) build_tables();
    if (++epoch == 0 || stride != cache_stride) {
        memset(cache[0].stamp, 0, sizeof cache[0].stamp);
        memset(cache[1].stamp, 0, sizeof cache[1].stamp);
        cache_stride = stride;
        epoch = 1;
    }
    for (unsigned base = 0; base < 65536; base += 256) {
        const unsigned page = base >> 8;
        const uint32_t stamp = v->pages ? v->pages[page] : 0;
        if (epoch != 1 && stamp && stamp == seen[page]) continue;
        seen[page] = stamp;
        if (epoch != 1 && !memcmp(v->vram + base, mirror + base, 256)) continue;
        for (unsigned p = base; p < base + 256; p += 32)
            if (epoch == 1 || memcmp(v->vram + p, mirror + p, 32)) changed[p >> 5] = epoch;
        memcpy(mirror + base, v->vram + base, 256);
    }
}

static const int plane_cells[4] = { 32, 64, 32, 128 };

/* Bring count cells of one row up to date, starting at cell column first. */
static void update_cells(const View *v, PlaneCache *c, unsigned base, unsigned row, unsigned first, unsigned count, unsigned stride)
{
    const unsigned cells = stride >> 3;
    for (; count; --count, first = (first + 1) & (cells - 1)) {
        const unsigned i = row * cells + first;
        const unsigned tile = vw(v, base + i * 2);
        const uint32_t version = changed[tile & 2047];
        if (c->stamp[i] == version && c->entry[i] == tile) continue;
        c->stamp[i] = version;
        c->entry[i] = (uint16_t)tile;
        uint8_t *dst = c->pixels + row * 8 * stride + first * 8;
        for (unsigned y = 0; y < 8; ++y) decode_row(v, dst + y * stride, tile, y);
    }
}

static void copy_wrapped(uint8_t *dst, const uint8_t *row, unsigned at, unsigned n, unsigned stride)
{
    while (n) {
        unsigned take = stride - at;
        if (take > n) take = n;
        memcpy(dst, row + at, take);
        dst += take; n -= take; at = 0;
    }
}

typedef struct { unsigned base, row; } Loaded;

static void draw_plane(const View *v, uint8_t *out, int line, int plane, int w, int stride, int height, Loaded *loaded)
{
    PlaneCache *c = &cache[plane];
    const unsigned base = plane ? (v->reg[4] & 7u) << 13 : (v->reg[2] & 0x38u) << 10;
    const int mode = v->reg[11] & 3;
    const int at = mode == 0 ? 0 : mode == 1 ? line & 7 : mode == 2 ? line & ~7 : line;
    const unsigned hs = vw(v, ((v->reg[13] & 63u) << 10) + at * 4 + plane * 2) & 0x3FF;
    const unsigned xmask = stride - 1, ymask = height - 1;
    if (!(v->reg[11] & 4)) {
        const unsigned y = (line + v->vsram[plane]) & ymask, row = y >> 3;
        if (loaded->base != base || loaded->row != row) {
            update_cells(v, c, base, row, 0, stride >> 3, stride);
            loaded->base = base; loaded->row = row;
        }
        copy_wrapped(out, c->pixels + y * stride, (0u - hs) & xmask, w, stride);
        return;
    }
    /* Every 16 pixel column has its own vertical scroll. The columns move
     * with the lower horizontal scroll bits. The part of a column that this
     * uncovers on the left uses both planes' last value. */
    const int shift = hs & 15;
    loaded->row = ~0u;
    for (int col = shift ? -1 : 0; col * 16 + shift < w; ++col) {
        int x = col * 16 + shift, n = 16;
        unsigned vs = col < 0 ? (w == 320 ? v->vsram[38] & v->vsram[39] : 0) : v->vsram[(col * 2 + plane) % 40];
        const unsigned y = (line + vs) & ymask;
        unsigned src = (unsigned)(x - (int)hs) & xmask;
        update_cells(v, c, base, y >> 3, src >> 3, 2, stride);
        if (x < 0) { n += x; src = (src - (unsigned)x) & xmask; x = 0; }
        if (x + n > w) n = w - x;
        copy_wrapped(out + x, c->pixels + y * stride, src, n, stride);
    }
}

/* The status bar. It replaces plane A and never scrolls. */
static void draw_window(const View *v, uint8_t *out, int line, int w)
{
    const int hp = (v->reg[17] & 0x1F) * 16, right = v->reg[17] & 0x80;
    const int vp = (v->reg[18] & 0x1F) * 8, down = v->reg[18] & 0x80;
    int first = 0, last = w;
    if (down ? line < vp : line >= vp) {
        if (right) first = hp; else last = hp < w ? hp : w;
    }
    const unsigned cells = w == 320 ? 64 : 32;
    const unsigned base = (v->reg[3] & (w == 320 ? 0x3Cu : 0x3Eu)) << 10;
    for (int x = first; x < last; x += 8)
        decode_row(v, out + x, vw(v, base + ((line >> 3) * cells + (x >> 3)) * 2), line & 7);
}

/* ---- sprites ----
 * Walk the linked table once and queue the sprites that cross each row. The
 * cap on the walk also bounds a table that links back to itself. */
enum { MAX_SPRITES = 80 };
typedef struct {
    int x, y, first, end, width, height;
    unsigned tile;
} Sprite;
typedef struct {
    uint8_t order[MAX_SPRITES];
    uint8_t count, started, masked;
    int16_t first, end, dots;
} SpriteLine;
static Sprite sprites[MAX_SPRITES];
static SpriteLine rows[VDP_H];

static void index_sprites(const View *v, int from, int w)
{
    const int h40 = w == 320, limit = h40 ? MAX_SPRITES : 64;
    const unsigned table = (v->reg[5] & (h40 ? 0x7Eu : 0x7Fu)) << 9;
    int link = 0;
    for (int line = from; line < VDP_H; ++line) {
        SpriteLine *r = &rows[line];
        r->count = r->started = r->masked = 0;
        r->first = (int16_t)w;
        r->end = r->dots = 0;
    }
    for (int k = 0; k < limit; ++k) {
        const uint8_t *half = v->sat + link * 8;
        const unsigned e = table + link * 8, x = vw(v, e + 6) & 0x1FF;
        Sprite *s = &sprites[k];
        s->x = (int)x - 128;
        s->y = (int)((half[0] << 8 | half[1]) & 0x1FF) - 128;
        s->tile = vw(v, e + 4);
        s->width = (((half[2] >> 2) & 3) + 1) * 8;
        s->height = ((half[2] & 3) + 1) * 8;
        s->first = s->x < 0 ? 0 : s->x;
        s->end = s->x + s->width < w ? s->x + s->width : w;
        int bottom = s->y + s->height;
        if (bottom > VDP_H) bottom = VDP_H;
        for (int line = s->y < from ? from : s->y; line < bottom; ++line) {
            SpriteLine *r = &rows[line];
            if (r->masked) continue;
            if (vdp_sprite_limit && (r->started == (h40 ? 20 : 16) || r->dots >= w)) continue;
            /* A sprite at X=0 hides the ones after it on the line, but only
             * if another sprite came first. */
            if (!x && r->started) { r->masked = 1; continue; }
            r->dots = (int16_t)(r->dots + s->width);
            if (x) ++r->started;
            if (s->first >= s->end) continue;
            r->order[r->count++] = (uint8_t)k;
            if (r->first > s->first) r->first = (int16_t)s->first;
            if (r->end < s->end) r->end = (int16_t)s->end;
        }
        link = half[3] & 0x7F;
        if (!link || link >= limit) break;
    }
}

/* Only the range [first, end) of out is used. Draw back to front so that the
 * earliest opaque sprite wins. */
static void draw_sprites(const View *v, uint8_t *out, const SpriteLine *r, int line)
{
    memset(out + r->first, 0, r->end - r->first);
    for (int k = r->count - 1; k >= 0; --k) {
        const Sprite *s = &sprites[r->order[k]];
        const unsigned t = s->tile, flags = attrs(t);
        int y = line - s->y;
        if (t & 0x1000) y = s->height - 1 - y;
        /* Patterns run down each column, then to the right. */
        const unsigned base = (t & 0x7FF) * 32 + y * 4, column = s->height * 4;
        if (!(t & 0x800) && s->end - s->first == s->width) {
            unsigned p = base;
            for (int i = s->first; i < s->end; i += 8, p += column) {
                const uint8_t *q = v->vram + (p & 65535);
                for (int j = 0; j < 4; ++j) {
                    const unsigned pair = q[j];
                    if (pair & 0xF0) out[i + 2*j] = (uint8_t)(flags | pair >> 4);
                    if (pair & 0x0F) out[i + 2*j+1] = (uint8_t)(flags | (pair & 15));
                }
            }
            continue;
        }
        const int step = t & 0x800 ? -1 : 1;
        int src = s->first - s->x;
        if (step < 0) src = s->width - 1 - src;
        for (int i = s->first; i < s->end; ++i, src += step) {
            const unsigned pair = v->vram[(base + (src >> 3) * column + ((src & 7) >> 1)) & 65535];
            const unsigned idx = src & 1 ? pair & 15 : pair >> 4;
            if (idx) out[i] = (uint8_t)(flags | idx);
        }
    }
}

/* ---- output ---- */
typedef struct {
    uint32_t pal[64], shadow[64], high[64];
    uint32_t plain[256];   /* by merged pixel */
    uint32_t lit[128];     /* by shaded pixel */

} Colors;
static Colors colors;

static void set_color(const View *v, int i)
{
    Colors *c = &colors;
    c->pal[i] = mkcol(v->cram[i], lv_norm);
    c->shadow[i] = mkcol(v->cram[i], lv_shad);
    c->high[i] = mkcol(v->cram[i], lv_high);
    if (i & 15) {
        c->plain[i] = c->plain[i | 128] = c->pal[i];
        c->lit[i] = c->shadow[i];
        c->lit[i | 64] = c->pal[i];
    }
}
static void set_backdrop(const View *v)
{
    Colors *c = &colors;
    const int bg = v->reg[7] & 63;
    for (int i = 0; i < 256; i += 16) c->plain[i] = c->pal[bg];
    for (int i = 0; i < 64; i += 16) { c->lit[i] = c->shadow[bg]; c->lit[i | 64] = c->pal[bg]; }
}

static void compose(uint32_t *dst, const uint32_t *pal, const uint8_t *table, const uint8_t *a, const uint8_t *b, int n)
{
    while (n >= 8) {
        for (int j = 0; j < 8; ++j) dst[j] = pal[table[a[j] << 8 | b[j]]];
        a += 8; b += 8; dst += 8; n -= 8;
    }
    while (n-- > 0) *dst++ = pal[table[*a++ << 8 | *b++]];
}

static void compose_sprites(uint32_t *dst, const uint8_t *a, const uint8_t *b, const uint8_t *spr, int n)
{
    for (int i = 0; i < n; ++i) {
        const unsigned under = merge[a[i] << 8 | b[i]];
        dst[i] = colors.plain[merge[spr[i] << 8 | under]];
    }
}

/* With shadows on, colors 62 and 63 of a sprite brighten or darken what lies
 * behind them, and the last color of the other palettes is never shadowed. */
static void compose_shaded(const View *v, uint32_t *dst, const uint8_t *a, const uint8_t *b, const uint8_t *spr, int n)
{
    const unsigned bg = v->reg[7] & 63;
    for (int i = 0; i < n; ++i) {
        const unsigned pair = a[i] << 8 | b[i], under = merge[pair], lit = shaded[pair] & 64, s = spr[i];
        if (!s || (!(s & 128) && (under & 128))) { dst[i] = colors.lit[shaded[pair]]; continue; }
        const unsigned c = s & 63, behind = under ? under & 63 : bg;
        if (c == 62) dst[i] = lit ? colors.high[behind] : colors.pal[behind];
        else if (c == 63) dst[i] = colors.shadow[behind];
        else dst[i] = (s & 128) || lit || (c & 15) == 14 ? colors.pal[c] : colors.shadow[c];
    }
}

static void render(View *v, const BLRaster *change, unsigned changes, uint32_t *fb, int pitch)
{
    static uint8_t la[VDP_MAX_W + 8], lb[VDP_MAX_W + 8], ls[VDP_MAX_W + 40];
    const int w = (v->reg[12] & 0x81) ? 320 : 256;
    int stride = plane_cells[v->reg[16] & 3] * 8;
    int height = plane_cells[(v->reg[16] >> 4) & 3] * 8;
    if (stride == 1024 && height > 256) height = 256;
    if (height == 1024 && stride > 256) stride = 256;
    Loaded loaded[2] = { { ~0u, ~0u }, { ~0u, ~0u } };
    prepare_cache(v, stride);
    for (int i = 0; i < 64; ++i) set_color(v, i);
    set_backdrop(v);
    index_sprites(v, 0, w);
    int move = -1;          /* line on which a new sprite table takes effect */
    for (int line = 0; line < VDP_H; ++line, fb += pitch) {
        int backdrop = 0;
        for (; changes && change->line <= line; --changes, ++change) {
            const unsigned i = change->index;
            if (change->kind == BL_CRAM) {
                v->cram[i & 63] = (uint16_t)change->value;
                set_color(v, i & 63);
                if ((i & 63) == (v->reg[7] & 63u)) backdrop = 1;
            } else if (change->kind == BL_VSRAM) {
                if (i < 40) v->vsram[i] = (uint16_t)change->value;
            } else {
                v->reg[i & 31] = (uint8_t)change->value;
                /* The chip has already picked the sprites for this line. */
                if (i == 5) move = line + 1;
                if (i == 7) backdrop = 1;
            }
        }
        if (backdrop) set_backdrop(v);
        if (move == line) index_sprites(v, line, w);
        if (!(v->reg[1] & 0x40)) {
            const uint32_t bg = colors.plain[0];
            for (int i = 0; i < w; ++i) fb[i] = bg;
            continue;
        }
        draw_plane(v, lb, line, 1, w, stride, height, &loaded[1]);
        draw_plane(v, la, line, 0, w, stride, height, &loaded[0]);
        if ((v->reg[17] | v->reg[18]) & 0x9F) draw_window(v, la, line, w);
        const SpriteLine *r = &rows[line];
        const int first = r->count ? r->first : w, end = r->count ? r->end : w;
        const int sh = v->reg[12] & 8;
        const uint32_t *pal = sh ? colors.lit : colors.plain;
        const uint8_t *table = sh ? shaded : merge;
        compose(fb, pal, table, la, lb, first);
        if (r->count) {
            draw_sprites(v, ls, r, line);
            if (sh) compose_shaded(v, fb + first, la + first, lb + first, ls + first, end - first);
            else compose_sprites(fb + first, la + first, lb + first, ls + first, end - first);
            compose(fb + end, pal, table, la + end, lb + end, w - end);
        }
    }
}

void bl_render_pitch(const BLFrame *f, unsigned *surface, unsigned pitch)
{
    if (pitch < VDP_MAX_W) return;
    view.vram = f->vram;
    view.sat = f->sat;
    view.pages = f->revision ? f->pages : NULL;
    memcpy(view.reg, f->reg, sizeof view.reg);
    memcpy(view.cram, f->cram, sizeof view.cram);
    memcpy(view.vsram, f->vsram, sizeof view.vsram);
    render(&view, f->raster, f->rasters < BL_RASTERS ? f->rasters : BL_RASTERS, surface, (int)pitch);
}

void bl_render(const BLFrame *frame, unsigned *surface) { bl_render_pitch(frame, surface, BL_PITCH); }
