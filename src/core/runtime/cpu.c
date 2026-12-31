/* Runtime support for recompiled 68000 code: dispatch, interrupts, idling. */
#include "cpu.h"
#include "../state.h"

cpu_t R;
uint32_t cpu_cur_pc;
int cpu_end;
const char *cpu_error;
uint32_t cpu_error_pc;
recomp_fn (*cpu_lookup)(uint32_t pc);

void cpu_fatal(const char *msg, uint32_t pc)
{
    cpu_error = msg;
    cpu_error_pc = pc;
    cpu_end = 1;
}

void cpu_dispatch(uint32_t pc)
{
    pc &= 0xFFFFFF;
    recomp_fn fn = cpu_lookup(pc);
    if (fn) { fn(pc); return; }
    /* The game copies its horizontal interrupt handlers to work RAM and
     * rewrites their operands on every line. Cartridge code that the
     * translator did not find runs here too, only slower. */
    if (!(pc & 1) && (pc >= 0xE00000 || pc + 10 <= g_rom_size)) { cpu_interpret(pc); return; }
    cpu_fatal("jump outside code", pc);
}

void cpu_irq(uint32_t pc, int level)
{
    uint16_t sr = cpu_get_sr();
    cpu_set_sr((sr & 0x00FFu) | 0x2000u | (uint32_t)level << 8);
    PUSH32(pc);
    PUSH16(sr);
    g_run -= 44;
    cpu_dispatch(R32(0x60u + 4u * (uint32_t)level));
    if (!cpu_end && R.pc != pc) cpu_fatal("interrupt returned to unexpected address", R.pc);
}

void cpu_reset(void)
{
    for (int i = 0; i < 8; i++) R.d[i] = R.a[i] = 0;
    cpu_error = 0; cpu_error_pc = cpu_cur_pc = 0; cpu_end = 0;
    R.usp = 0;
    R.srh = 0x27;
    R.x = R.n = R.z = R.v = R.c = 0;
    R.a[7] = R32(0);
    R.pc = R32(4) & 0xFFFFFF;
}

void cpu_run_frame(void)
{
    if (cpu_error) return;
    cpu_end = 0;
    while (!cpu_end) cpu_dispatch(R.pc);
}

void cpu_frame_yield(void)
{
    R.pc = cpu_cur_pc;
    cpu_end = 1;
}

/* $202 is an instruction that branches to itself. */
void bl_wait(void)
{
    if (g_run > 0) g_run = 0;
}

/* The main loop at $400 only stirs two random numbers while the interrupt
 * does all the work. How often it runs decides what the game sees, so do the
 * same number of rounds, but do them in one go. One round is the 15
 * instructions at $400 to $43A. Dropping the unfinished round also means that
 * a horizontal interrupt starts on time instead of waiting for a division,
 * which keeps mid-screen effects from jittering. */
#define IDLE_ROUND 480
void bl_idle(void)
{
    if (g_run <= 0) return;
    int n = g_run / IDLE_ROUND;
    uint32_t a = gen_ram_r16(0x904E), b = gen_ram_r16(0x9050);
    bl_wait();
    while (n-- > 0) {
        a = (a * 0x23u + 0x929u) % 0x11D7u;
        b = (b * a + 0xA5Au) % 0xE5Au;
    }
    W16(0xFF904E, a);
    W16(0xFF9050, b);
}

void cpu_state(State *s)
{
    STATE(s, R.d); STATE(s, R.a); STATE(s, R.usp); STATE(s, R.pc);
    STATE(s, R.x); STATE(s, R.n); STATE(s, R.z); STATE(s, R.v); STATE(s, R.c);
    STATE(s, R.srh);
}
