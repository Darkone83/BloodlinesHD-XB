/* The interpreter and the translator must charge the same time for every
 * instruction. Reads "opcode cycles" pairs from the Python table. */
#include "runtime/cpu.h"
#include <assert.h>
#include <stdio.h>
#include "runtime/interp.c"
cpu_t R; uint32_t cpu_cur_pc; int cpu_end; int32_t g_run; uint32_t g_limit; int g_irq;
uint8_t g_ram[0x10000];
recomp_fn (*cpu_lookup)(uint32_t);
int gen_event(int m) { (void)m; return 0; }
void cpu_dispatch(uint32_t p) { (void)p; }
void cpu_irq(uint32_t p, int l) { (void)p; (void)l; }
void cpu_fatal(const char *m, uint32_t p) { (void)m; (void)p; cpu_end = 1; }
uint32_t gen_bus_read8(uint32_t a) { (void)a; return 0; }
uint32_t gen_bus_read16(uint32_t a) { (void)a; return 0; }
uint32_t gen_bus_read32(uint32_t a) { (void)a; return 0; }
void gen_bus_write8(uint32_t a, uint32_t v) { (void)a; (void)v; }
void gen_bus_write16(uint32_t a, uint32_t v) { (void)a; (void)v; }
void gen_bus_write32(uint32_t a, uint32_t v) { (void)a; (void)v; }
int main(void)
{
    unsigned op, want, n = 0;
    while (scanf("%u %u", &op, &want) == 2) {
        W16(0xFF1000, op);
        W16(0xFF1002, 0x5A5A);
        const unsigned got = cpu_cost(0xFF1000);
        if (got != want) { printf("Opcode %04x: %u cycles, translator charges %u\n", op, got, want); return 1; }
        ++n;
    }
    assert(n > 40000);
    printf("Instruction costs agree on %u opcodes\n", n);
    return 0;
}
