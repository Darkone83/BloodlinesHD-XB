/* A small 68000 interpreter.
 *
 * It runs the interrupt handlers that the game builds in work RAM, and any
 * cartridge code that the translator missed. It shares its arithmetic, clock
 * and interrupt handling with the generated code, and hands over to that code
 * as soon as a call or branch reaches it. */
#include "cpu.h"

static const uint8_t ea_cost[8] = { 0, 0, 4, 4, 6, 8, 10, 0 };
static const uint8_t ea7_cost[8] = { 8, 12, 8, 10, 4, 0, 0, 0 };

static unsigned eac(unsigned my, unsigned ry, unsigned size)
{
    unsigned n = my == 7 ? ea7_cost[ry] : ea_cost[my];
    return size == 4 && my > 1 ? n + 4 : n;
}
static unsigned alu_cost(unsigned op, unsigned my, unsigned ry, unsigned size)
{
    if (op & 0x100) return (size == 4 ? 12 : 8) + eac(my, ry, size);
    if (size != 4) return 4 + eac(my, ry, size);
    return (my < 2 || (my == 7 && ry == 4) ? 8 : 6) + eac(my, ry, 4);
}

/* Must match tools/recompiler/cycles.py. */
unsigned cpu_cost(uint32_t pc)
{
    static const uint8_t bitreg[4] = { 6, 6, 8, 6 };
    static const uint8_t jmp[8] = { 8, 8, 8, 8, 8, 10, 14, 0 }, jmp7[8] = { 10, 12, 10, 14, 10, 10, 10, 10 };
    static const uint8_t lea[8] = { 4, 4, 4, 4, 4, 8, 12, 0 }, lea7[8] = { 8, 12, 8, 12, 4, 4, 4, 4 };
    const unsigned op = R16(pc), line = op >> 12, my = (op >> 3) & 7, ry = op & 7;
    const unsigned rx = (op >> 9) & 7, ssz = (op >> 6) & 3, size = ssz < 3 ? 1u << ssz : 0;
    switch (line) {
    case 0:
        if ((op & 0xFFBF) == 0x003C || (op & 0xFFBF) == 0x023C || (op & 0xFFBF) == 0x0A3C) return 20;
        if ((op & 0x0100) || (op & 0x0F00) == 0x0800) {
            if ((op & 0x0100) && my == 1) return op & 0x40 ? 24 : 16;
            const unsigned extra = op & 0x0100 ? 0 : 4;
            if (!my) return bitreg[ssz] + extra;
            return (ssz ? 8 : 4) + eac(my, ry, 1) + extra;
        }
        if (rx == 6) return my ? (size == 4 ? 12 : 8) + eac(my, ry, size) : size == 4 ? 14 : 8;
        if (!my) return size == 4 ? 16 : 8;
        return (size == 4 ? 20 : 12) + eac(my, ry, size);
    case 1: case 2: case 3: {
        const unsigned s = line == 1 ? 1 : line == 3 ? 2 : 4, d = (op >> 6) & 7;
        return 4 + eac(my, ry, s) + eac(d == 4 ? 3 : d, rx, s);
    }
    case 4:
        if (op == 0x4E71) return 4;
        if (op == 0x4E73 || op == 0x4E77) return 20;
        if (op == 0x4E75) return 16;
        if ((op & 0xFFF0) == 0x4E60) return 4;
        if ((op & 0xFFF8) == 0x4E50) return 16;
        if ((op & 0xFFF8) == 0x4E58) return 12;
        if ((op & 0xFF80) == 0x4E80) return (my == 7 ? jmp7[ry] : jmp[my]) + (op & 0x40 ? 0 : 8);
        if ((op & 0xFFF8) == 0x4840 || (op & 0xFFF8) == 0x4880 || (op & 0xFFF8) == 0x48C0) return 4;
        if ((op & 0xFB80) == 0x4880) {
            unsigned mask = R16(pc + 2), n = 0;
            while (mask) { n += mask & 1; mask >>= 1; }
            return eac(my == 3 || my == 4 ? 2 : my, ry, 2) + (op & 0x400 ? 8 : 4) + n * (op & 0x40 ? 8 : 4);
        }
        if ((op & 0xF1C0) == 0x41C0) return my == 7 ? lea7[ry] : lea[my];
        if ((op & 0xFFC0) == 0x4840) return (my == 7 ? lea7[ry] : lea[my]) + 8;
        if ((op & 0xFFC0) == 0x40C0) return my ? 8 + eac(my, ry, 2) : 6;
        if ((op & 0xFFC0) == 0x44C0 || (op & 0xFFC0) == 0x46C0) return 12 + eac(my, ry, 2);
        if ((op & 0xFFC0) == 0x4800) return my ? 8 + eac(my, ry, 1) : 6;
        if ((op & 0xFFC0) == 0x4AC0) return my ? 10 + eac(my, ry, 1) : 4;
        if ((op & 0xFF00) == 0x4A00) return 4 + eac(my, ry, size);
        if (!my) return size == 4 ? 6 : 4;
        return (size == 4 ? 12 : 8) + eac(my, ry, size);
    case 5:
        if (ssz == 3) return my == 1 ? 10 : my ? 8 + eac(my, ry, 1) : 5;
        if (my == 1) return 8;
        if (!my) return size == 4 ? 8 : 4;
        return (size == 4 ? 12 : 8) + eac(my, ry, size);
    case 6: return (op & 0xFF00) == 0x6100 ? 18 : 10;
    case 7: return 4;
    case 8: case 0xC:
        if (ssz == 3)
            return (line == 0xC ? (op & 0x100 ? 54 : 50) : (op & 0x100 ? 140 : 110)) + eac(my, ry, 2);
        if ((op & 0x1F0) == 0x100) return op & 8 ? 18 : 6;
        if (line == 0xC && ((op & 0x1F8) == 0x140 || (op & 0x1F8) == 0x148 || (op & 0x1F8) == 0x188)) return 6;
        return alu_cost(op, my, ry, size);
    case 9: case 0xD:
        if (ssz == 3) {
            if (op & 0x100) return (my < 2 || (my == 7 && ry == 4) ? 8 : 6) + eac(my, ry, 4);
            return 8 + eac(my, ry, 2);
        }
        if ((op & 0x130) == 0x100) return op & 8 ? (size == 4 ? 30 : 18) : size == 4 ? 8 : 4;
        return alu_cost(op, my, ry, size);
    case 0xB:
        if (ssz == 3) return 6 + eac(my, ry, op & 0x100 ? 4 : 2);
        if (op & 0x100) {
            if (my == 1) return size == 4 ? 20 : 12;
            if (!my) return size == 4 ? 8 : 4;
            return (size == 4 ? 12 : 8) + eac(my, ry, size);
        }
        return (size == 4 ? 6 : 4) + eac(my, ry, size);
    case 0xE:
        if (ssz == 3) return 8 + eac(my, ry, 2);
        return (size == 4 ? 8 : 6) + 2 * (op & 0x20 ? 4 : rx ? rx : 8);
    }
    return 4;
}

/* The instruction being decoded. */
static uint32_t at;
static uint32_t next16(void) { uint32_t v = R16(at); at += 2; return v; }
static uint32_t next32(void) { uint32_t v = R32(at); at += 4; return v; }

static uint32_t indexed(uint32_t base)
{
    const uint32_t ext = next16(), r = (ext >> 12) & 7;
    const uint32_t v = ext & 0x8000 ? R.a[r] : R.d[r];
    return base + SX8(ext) + (ext & 0x800 ? v : SX16(v));
}

/* Address of a memory operand. */
static uint32_t address(unsigned mode, unsigned reg, unsigned size)
{
    const uint32_t step = reg == 7 && size == 1 ? 2 : size;
    uint32_t v, here;
    switch (mode) {
    case 2: return R.a[reg];
    case 3: v = R.a[reg]; R.a[reg] += step; return v;
    case 4: return R.a[reg] -= step;
    case 5: v = R.a[reg]; return v + SX16(next16());
    case 6: return indexed(R.a[reg]);
    default: break;
    }
    here = at;
    switch (reg) {
    case 0: v = next16(); return SX16(v);
    case 1: return next32();
    case 2: v = next16(); return here + SX16(v);
    default: return indexed(here);
    }
}

typedef struct { int kind; unsigned reg, size; uint32_t addr; } operand; /* 0 Dn, 1 An, 2 memory, 3 immediate */

static uint32_t cut(uint32_t v, unsigned size) { return size == 1 ? v & 0xFF : size == 2 ? v & 0xFFFF : v; }

static operand locate(unsigned mode, unsigned reg, unsigned size)
{
    operand o = { 2, reg, size, 0 };
    if (mode < 2) o.kind = (int)mode;
    else if (mode == 7 && reg == 4) {
        o.kind = 3;
        o.addr = size == 4 ? next32() : cut(next16(), size);
    } else o.addr = address(mode, reg, size);
    return o;
}
static uint32_t load(const operand *o)
{
    switch (o->kind) {
    case 0: return cut(R.d[o->reg], o->size);
    case 1: return cut(R.a[o->reg], o->size);
    case 3: return o->addr;
    }
    return o->size == 1 ? R8(o->addr) : o->size == 2 ? R16(o->addr) : R32(o->addr);
}
static void store(const operand *o, uint32_t v)
{
    if (o->kind == 0) {
        if (o->size == 1) SET_DB(o->reg, v); else if (o->size == 2) SET_DW(o->reg, v); else R.d[o->reg] = v;
    } else if (o->kind == 1) R.a[o->reg] = v;
    else if (o->size == 1) W8(o->addr, v);
    else if (o->size == 2) W16(o->addr, v);
    else W32(o->addr, v);
}

#define SIZED(name) \
static uint32_t name(unsigned size, uint32_t s, uint32_t d) \
{ return size == 1 ? name##8(s, d) : size == 2 ? name##16(s, d) : name##32(s, d); }
SIZED(ADD) SIZED(SUB) SIZED(ADDX) SIZED(SUBX)
static void CMP(unsigned size, uint32_t s, uint32_t d)
{ if (size == 1) CMP8(s, d); else if (size == 2) CMP16(s, d); else CMP32(s, d); }
static uint32_t LOGIC(unsigned size, uint32_t r)
{ r = cut(r, size); if (size == 1) LOGIC8(r); else if (size == 2) LOGIC16(r); else LOGIC32(r); return r; }

static uint32_t shift(unsigned kind, unsigned size, uint32_t v, int n)
{
#define ROW(f) (size == 1 ? f##8(v, n) : size == 2 ? f##16(v, n) : f##32(v, n))
    switch (kind) {
    case 0: return ROW(ASR); case 1: return ROW(ASL);
    case 2: return ROW(LSR); case 3: return ROW(LSL);
    case 4: return ROW(ROXR); case 5: return ROW(ROXL);
    case 6: return ROW(ROR); default: return ROW(ROL);
    }
#undef ROW
}

static int holds(unsigned cc)
{
    switch (cc) {
    case 0: return CC_T; case 1: return CC_F; case 2: return CC_HI; case 3: return CC_LS;
    case 4: return CC_CC; case 5: return CC_CS; case 6: return CC_NE; case 7: return CC_EQ;
    case 8: return CC_VC; case 9: return CC_VS; case 10: return CC_PL; case 11: return CC_MI;
    case 12: return CC_GE; case 13: return CC_LT; case 14: return CC_GT; default: return CC_LE;
    }
}

/* One instruction other than a jump, call, branch or return. Returns 0 if the
 * opcode is not a valid 68000 instruction. */
static int execute(unsigned op)
{
    const unsigned line = op >> 12, my = (op >> 3) & 7, ry = op & 7, rx = (op >> 9) & 7;
    const unsigned ssz = (op >> 6) & 3, size = ssz < 3 ? 1u << ssz : 0;
    operand s, d;
    uint32_t v, r;
    switch (line) {
    case 0:
        if ((op & 0xFFBF) == 0x003C || (op & 0xFFBF) == 0x023C || (op & 0xFFBF) == 0x0A3C) {
            v = next16();
            r = cpu_get_sr();
            if (!(op & 0x40)) { v &= 0xFF; if (rx == 1) v |= 0xFF00; }
            r = rx == 0 ? r | v : rx == 1 ? r & v : r ^ v;
            if (op & 0x40) cpu_set_sr(r); else cpu_set_ccr(r);
            return 1;
        }
        if ((op & 0x0100) && my == 1) {              /* MOVEP */
            const uint32_t a = R.a[ry] + SX16(next16());
            const int n = op & 0x40 ? 4 : 2;
            r = 0;
            for (int i = 0; i < n; ++i) {
                const int by = 8 * (n - 1 - i);
                if (op & 0x80) W8(a + 2 * i, R.d[rx] >> by); else r |= R8(a + 2 * i) << by;
            }
            if (!(op & 0x80)) { if (n == 4) R.d[rx] = r; else SET_DW(rx, r); }
            return 1;
        }
        if ((op & 0x0100) || (op & 0x0F00) == 0x0800) {
            const uint32_t bit = op & 0x0100 ? R.d[rx] : next16();
            d = locate(my, ry, my ? 1 : 4);
            r = 1u << (bit & (my ? 7 : 31));
            v = load(&d);
            R.z = (v & r) == 0;
            if (ssz) store(&d, ssz == 1 ? v ^ r : ssz == 2 ? v & ~r : v | r);
            return 1;
        }
        if (ssz == 3 || rx == 7) return 0;
        s = locate(7, 4, size);
        d = locate(my, ry, size);
        v = load(&d);
        switch (rx) {
        case 0: r = LOGIC(size, v | s.addr); break;
        case 1: r = LOGIC(size, v & s.addr); break;
        case 2: r = SUB(size, s.addr, v); break;
        case 3: r = ADD(size, s.addr, v); break;
        case 5: r = LOGIC(size, v ^ s.addr); break;
        case 6: CMP(size, s.addr, v); return 1;
        default: return 0;
        }
        store(&d, r);
        return 1;
    case 1: case 2: case 3: {
        const unsigned n = line == 1 ? 1 : line == 3 ? 2 : 4, dm = (op >> 6) & 7;
        s = locate(my, ry, n);
        v = load(&s);
        if (dm == 1) { R.a[rx] = n == 2 ? SX16(v) : v; return 1; }
        d = locate(dm, rx, n);
        LOGIC(n, v);
        store(&d, v);
        return 1;
    }
    case 4:
        if (op == 0x4E71) return 1;
        if ((op & 0xFFF0) == 0x4E60) { if (op & 8) R.a[ry] = R.usp; else R.usp = R.a[ry]; return 1; }
        if ((op & 0xFFF8) == 0x4E50) { v = SX16(next16()); PUSH32(R.a[ry]); R.a[ry] = R.a[7]; R.a[7] += v; return 1; }
        if ((op & 0xFFF8) == 0x4E58) { R.a[7] = R.a[ry]; R.a[ry] = POP32(); return 1; }
        if ((op & 0xFFF8) == 0x4840) { R.d[ry] = R.d[ry] >> 16 | R.d[ry] << 16; LOGIC32(R.d[ry]); return 1; }
        if ((op & 0xFFF8) == 0x4880) { SET_DW(ry, SX8(R.d[ry])); LOGIC16(R.d[ry]); return 1; }
        if ((op & 0xFFF8) == 0x48C0) { R.d[ry] = SX16(R.d[ry]); LOGIC32(R.d[ry]); return 1; }
        if ((op & 0xFB80) == 0x4880) {               /* MOVEM */
            const unsigned n = op & 0x40 ? 4 : 2, mask = next16();
            uint32_t a;
            if (my == 4) {
                a = R.a[ry];
                for (int i = 15; i >= 0; --i) if (mask & (1u << (15 - i))) {
                    v = i < 8 ? R.d[i] : R.a[i - 8];
                    a -= n;
                    if (n == 4) W32(a, v); else W16(a, v);
                }
                R.a[ry] = a;
                return 1;
            }
            a = my == 3 ? R.a[ry] : address(my, ry, n);
            for (int i = 0; i < 16; ++i) if (mask & (1u << i)) {
                uint32_t *p = i < 8 ? &R.d[i] : &R.a[i - 8];
                if (op & 0x400) *p = n == 4 ? R32(a) : SX16(R16(a));
                else if (n == 4) W32(a, *p); else W16(a, *p);
                a += n;
            }
            if (my == 3) R.a[ry] = a;
            return 1;
        }
        if ((op & 0xF1C0) == 0x41C0) { R.a[rx] = address(my, ry, 4); return 1; }
        if ((op & 0xFFC0) == 0x4840) { v = address(my, ry, 4); PUSH32(v); return 1; }
        if ((op & 0xFFC0) == 0x40C0) { d = locate(my, ry, 2); store(&d, cpu_get_sr()); return 1; }
        if ((op & 0xFFC0) == 0x44C0) { s = locate(my, ry, 2); cpu_set_ccr(load(&s)); return 1; }
        if ((op & 0xFFC0) == 0x46C0) { s = locate(my, ry, 2); cpu_set_sr(load(&s)); return 1; }
        if ((op & 0xFFC0) == 0x4800) { d = locate(my, ry, 1); store(&d, SBCD(load(&d), 0)); return 1; }
        if ((op & 0xFFC0) == 0x4AC0) { d = locate(my, ry, 1); v = load(&d); LOGIC8(v); store(&d, v | 0x80); return 1; }
        if (ssz == 3) return 0;
        d = locate(my, ry, size);
        switch (op & 0xFF00) {
        case 0x4A00: LOGIC(size, load(&d)); return 1;
        case 0x4200: LOGIC(size, 0); store(&d, 0); return 1;
        case 0x4400: v = load(&d); store(&d, SUB(size, v, 0)); return 1;
        case 0x4000: v = load(&d); store(&d, SUBX(size, v, 0)); return 1;
        case 0x4600: v = load(&d); store(&d, LOGIC(size, ~v)); return 1;
        }
        return 0;
    case 5:
        if (ssz == 3) { d = locate(my, ry, 1); store(&d, holds((op >> 8) & 15) ? 0xFF : 0); return 1; }
        v = rx ? rx : 8;
        if (my == 1) { R.a[ry] += op & 0x100 ? (uint32_t)0 - v : v; return 1; }
        d = locate(my, ry, size);
        r = load(&d);
        store(&d, op & 0x100 ? SUB(size, v, r) : ADD(size, v, r));
        return 1;
    case 7: R.d[rx] = SX8(op); LOGIC32(R.d[rx]); return 1;
    case 8: case 0xC:
        if (ssz == 3) {
            s = locate(my, ry, 2);
            v = load(&s);
            if (line == 8) { if (op & 0x100) DIVS((int)rx, v, at); else DIVU((int)rx, v, at); return 1; }
            R.d[rx] = op & 0x100 ? (uint32_t)((int32_t)(int16_t)v * (int32_t)(int16_t)R.d[rx]) : v * (R.d[rx] & 0xFFFFu);
            LOGIC32(R.d[rx]);
            return 1;
        }
        if ((op & 0x1F0) == 0x100) {
            s = locate(op & 8 ? 4 : 0, ry, 1);
            v = load(&s);
            d = locate(op & 8 ? 4 : 0, rx, 1);
            r = load(&d);
            store(&d, line == 8 ? SBCD(v, r) : ABCD(v, r));
            return 1;
        }
        if (line == 0xC && ((op & 0x1F8) == 0x140 || (op & 0x1F8) == 0x148 || (op & 0x1F8) == 0x188)) {
            uint32_t *p = (op & 0x1F8) == 0x148 ? &R.a[rx] : &R.d[rx], *q = (op & 0x1F8) == 0x140 ? &R.d[ry] : &R.a[ry];
            v = *p; *p = *q; *q = v;
            return 1;
        }
        d = locate(my, ry, size);
        v = load(&d);
        r = LOGIC(size, line == 8 ? v | R.d[rx] : v & R.d[rx]);
        if (!(op & 0x100)) { d.kind = 0; d.reg = rx; }
        store(&d, r);
        return 1;
    case 9: case 0xD:
        if (ssz == 3) {
            s = locate(my, ry, op & 0x100 ? 4 : 2);
            v = load(&s);
            if (!(op & 0x100)) v = SX16(v);
            R.a[rx] += line == 9 ? (uint32_t)0 - v : v;
            return 1;
        }
        if ((op & 0x130) == 0x100) {
            s = locate(op & 8 ? 4 : 0, ry, size);
            v = load(&s);
            d = locate(op & 8 ? 4 : 0, rx, size);
            r = load(&d);
            store(&d, line == 9 ? SUBX(size, v, r) : ADDX(size, v, r));
            return 1;
        }
        d = locate(my, ry, size);
        v = load(&d);
        if (op & 0x100) r = line == 9 ? SUB(size, R.d[rx], v) : ADD(size, R.d[rx], v);
        else { r = line == 9 ? SUB(size, v, R.d[rx]) : ADD(size, v, R.d[rx]); d.kind = 0; d.reg = rx; }
        store(&d, r);
        return 1;
    case 0xB:
        if (ssz == 3) {
            s = locate(my, ry, op & 0x100 ? 4 : 2);
            v = load(&s);
            CMP32(op & 0x100 ? v : SX16(v), R.a[rx]);
            return 1;
        }
        if ((op & 0x100) && my == 1) {
            s = locate(3, ry, size); v = load(&s);
            d = locate(3, rx, size); CMP(size, v, load(&d));
            return 1;
        }
        d = locate(my, ry, size);
        v = load(&d);
        if (op & 0x100) store(&d, LOGIC(size, v ^ R.d[rx])); else CMP(size, v, R.d[rx]);
        return 1;
    case 0xE:
        if (ssz == 3) {
            d = locate(my, ry, 2);
            v = load(&d);
            store(&d, shift((rx & 3) * 2 + ((op >> 8) & 1), 2, v, 1));
            return 1;
        }
        d = locate(0, ry, size);
        store(&d, shift(((op >> 3) & 3) * 2 + ((op >> 8) & 1), size, load(&d),
                        op & 0x20 ? (int)(R.d[rx] & 63) : (int)(rx ? rx : 8)));
        return 1;
    }
    return 0;
}

void cpu_interpret(uint32_t pc)
{
    for (;;) {
        pc &= 0xFFFFFF;
        TICK(pc, (int)cpu_cost(pc));
        at = pc;
        const unsigned op = next16();
        uint32_t target;
        int call = 0;
        if (op == 0x4E75) { R.pc = POP32(); return; }
        if (op == 0x4E77) { cpu_set_ccr(POP16()); R.pc = POP32(); return; }
        if (op == 0x4E73) { uint32_t sr = POP16(); R.pc = POP32(); cpu_set_sr(sr); return; }
        if ((op & 0xFF80) == 0x4E80) {
            target = address((op >> 3) & 7, op & 7, 4);
            call = !(op & 0x40);
        } else if (op >> 12 == 6) {
            target = at + SX8(op);
            if (!(op & 0xFF)) { target = at; target += SX16(next16()); }
            call = (op & 0xFF00) == 0x6100;
            if (!call && !holds((op >> 8) & 15)) { pc = at; continue; }
        } else if ((op & 0xF0F8) == 0x50C8) {
            target = at;
            target += SX16(next16());
            if (holds((op >> 8) & 15)) { pc = at; continue; }
            const uint32_t n = (R.d[op & 7] - 1) & 0xFFFF;
            SET_DW(op & 7, n);
            if (n == 0xFFFF) { pc = at; continue; }
        } else {
            if (!execute(op)) { cpu_fatal("invalid opcode", pc); return; }
            if (cpu_end) return;
            pc = at;
            continue;
        }
        target &= 0xFFFFFF;
        if (call) {
            /* The call can come back here for more RAM code. */
            const uint32_t back = at;
            PUSH32(back);
            cpu_dispatch(target);
            if (cpu_end || R.pc != back) return;
            pc = back;
        } else {
            if (cpu_lookup(target)) { cpu_dispatch(target); return; }
            pc = target;
        }
    }
}
