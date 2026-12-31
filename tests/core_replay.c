/* Play every room with random input. Compare the translated code with the
 * interpreter, and both with stored results. Pass --print to list new ones. */
#include "game.h"
#include "runtime/cpu.h"
#include "sxp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { Rooms = 80, Ticks = 400 };
static BLFrame frame;
static short pcm[2 * BL_SAMPLES];
static unsigned hash;
static recomp_fn none(uint32_t pc) { (void)pc; return 0; }
static int rd(void *f, unsigned char *p, unsigned n) { return fread(p, 1, n, (FILE *)f) == n; }
static void add(const void *p, unsigned n)
{
    const unsigned char *b = p;
    while (n--) hash = (hash ^ *b++) * 16777619u;
}
static void run(int n, unsigned pad)
{
    while (n--) {
        if (!bl_capture(pad, &frame)) { printf("Stopped at %06x: %s\n", bl_fault_pc(), cpu_error); exit(1); }
        bl_audio(pcm);
    }
}
static unsigned play(int room, int who, int turbo, int interpret)
{
    unsigned seed = (unsigned)room * 7919u + (unsigned)who + 1;
    bl_turbo(turbo);
    if (!bl_launch()) exit(2);
    run(1135, 0);
    for (int i = 0; i < 3; ++i) { run(5, BL_START); run(200, 0); }
    run(5, BL_START); run(230, 0);
    for (int i = 0; i < 640; ++i) {
        if (i < 240) { W16(0xFFFB2A, room); W16(0xFF9126, room); }
        W16(0xFFFB08, who); W16(0xFFFB12, who);
        run(1, 0);
    }
    run(5, BL_START); run(5, 0); run(5, BL_START); run(20, 0);
    hash = 2166136261u;
    recomp_fn (*code)(uint32_t) = cpu_lookup;
    for (int i = 0; i < Ticks; ++i) {
        W16(0xFF9C10, 0x50);
        /* The idle loop's random numbers depend on how it is shortened.
         * Restart its current round so that both sides see the same ones. */
        if (R.pc >= 0x404 && R.pc <= 0x43A) R.a[7] += 4;
        if (R.pc >= 0x400 && R.pc <= 0x43A) R.pc = 0x400;
        if (g_run > 0 && R.pc == 0x400) g_run = 0;
        W16(0xFF904E, seed & 0xFFF); W16(0xFF9050, seed >> 20);
        seed = seed * 1103515245u + 12345u;
        if (interpret) cpu_lookup = none;
        run(1, (seed >> 16) & (i % 7 ? 0x79 : 0x7F));
        cpu_lookup = code;
        add(g_ram + 0x9400, 0xAA00 - 0x9400);
    }
    return hash;
}
/* Continue from here twice, the second time from a saved state on a machine
 * that has done something else since. Picture, sound and memory must match. */
static unsigned onward(unsigned seed)
{
    static unsigned picture[BL_PITCH * 224];
    hash = 2166136261u;
    for (int i = 0; i < 150; ++i) {
        seed = seed * 1103515245u + 12345u;
        W16(0xFF9C10, 0x50);
        run(1, (seed >> 16) & 0x7F);
        add(pcm, sizeof pcm);
        if (i % 10 == 0) {
            memset(picture, 0, sizeof picture);
            bl_render(&frame, picture);
            add(picture, sizeof picture);
        }
    }
    add(g_ram, sizeof g_ram); add(g_vram, sizeof g_vram); add(g_zram, sizeof g_zram);
    add(&R, sizeof R);
    return hash;
}
static int state_test(int room)
{
    static unsigned char state[BL_STATE_BYTES], again[BL_STATE_BYTES];
    BLPlace a = {0}, b = {0};
    const unsigned size = bl_save_state(state);
    const int playing = bl_place(&a);
    if (!size) return 0;
    const unsigned first = onward(room);
    if (room & 2) {
        if (!bl_music(BL_INTRO)) return 0;
        if (bl_save_state(again) || bl_load_state(state, size)) return 0;
        run(40, 0);
        if (!bl_launch()) return 0;
        run(room * 9, 0);
    }
    if (bl_load_state(state, size - 1) || !bl_load_state(state, size)) return 0;
    if (bl_save_state(again) != size || memcmp(state, again, size)) return 0;
    if (bl_place(&b) != playing || memcmp(&a, &b, sizeof a)) return 0;
    return onward(room) == first;
}
int main(int argc, char **argv)
{
    static const unsigned expected[Rooms] = {
#include "core_replay.inc"
    };
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END);
    const unsigned size = (unsigned)ftell(f);
    rewind(f);
    bl_unload();
    if (!sp_unpack(SP_BLOODLINES, size, rd, f, bl_image(), SP_MAX)) return 2;
    fclose(f);
    int bad = 0;
    for (int room = 0; room < Rooms; ++room) {
        if (room == 28 || room == 30) continue;            /* unused numbers */
        const int who = room & 1;
        const unsigned a = play(room, who, 0, 0), b = play(room, who, 0, 1);
        const int saved = state_test(room);
        play(room, 1 - who, 1, 0);
        if (argc > 2) { printf("[%d]=0x%08xu,\n", room, a); continue; }
        if (!saved || !state_test(room)) { printf("Room %02X: a saved state plays differently\n", room); bad = 1; }
        if (a != b) { printf("Room %02X: translator and interpreter disagree\n", room); bad = 1; }
        if (a != expected[room]) { printf("Room %02X: %08x, expected %08x\n", room, a, expected[room]); bad = 1; }
    }
    if (!bad && argc <= 2) printf("All rooms passed: %d ticks each, both characters and speeds. States resume exactly\n", Ticks);
    return bad;
}
