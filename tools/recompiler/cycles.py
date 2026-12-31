# SPDX-License-Identifier: GPL-3.0-only
"""68000 execution times in CPU cycles, from the M68000 user's manual.

The generated code charges one constant per instruction. Where the time
depends on data, use a typical value: a taken branch, a shift by four, and
average multiply and divide times. src/core/runtime/interp.c repeats these
rules, and tests/cost_table.py supplies opcodes and expected costs to tests/cost_tests.c.
"""
from .m68k import w

# Effective address times for byte/word operands. Long operands add 4.
_EA = {0: 0, 1: 0, 2: 4, 3: 4, 4: 6, 5: 8, 6: 10}
_EA7 = {0: 8, 1: 12, 2: 8, 3: 10, 4: 4}


def ea(mode, reg, size):
    n = _EA7.get(reg, 0) if mode == 7 else _EA[mode]
    return n + 4 if size == 4 and mode > 1 else n


def _dest(mode, reg, size):
    # A move writes through -(An) without the extra address cycle.
    return ea(3 if mode == 4 else mode, reg, size)


_JMP = {2: 8, 5: 10, 6: 14}
_JMP7 = {0: 10, 1: 12, 2: 10, 3: 14}


def cost(rom, a):
    op = w(rom, a)
    line, my, ry = op >> 12, (op >> 3) & 7, op & 7
    rx, ssz = (op >> 9) & 7, (op >> 6) & 3
    size = {0: 1, 1: 2, 2: 4}.get(ssz, 0)
    if line == 0:
        if op & 0xFFBF in (0x003C, 0x023C, 0x0A3C):
            return 20
        if op & 0x0100 or (op & 0x0F00) == 0x0800:
            if op & 0x0100 and my == 1:
                return 24 if op & 0x40 else 16
            extra = 0 if op & 0x0100 else 4
            if my == 0:
                return (6, 6, 8, 6)[ssz] + extra
            return (4 if ssz == 0 else 8) + ea(my, ry, 1) + extra
        if rx == 6:
            return ((14 if size == 4 else 8) if my == 0 else (12 if size == 4 else 8) + ea(my, ry, size))
        if my == 0:
            return 16 if size == 4 else 8
        return (20 if size == 4 else 12) + ea(my, ry, size)
    if line in (1, 2, 3):
        size = {1: 1, 3: 2, 2: 4}[line]
        return 4 + ea(my, ry, size) + _dest(ssz_mode(op), rx, size)
    if line == 4:
        if op == 0x4E71:
            return 4
        if op in (0x4E73, 0x4E77):
            return 20
        if op == 0x4E75:
            return 16
        if (op & 0xFFF0) == 0x4E60:
            return 4
        if (op & 0xFFF8) == 0x4E50:
            return 16
        if (op & 0xFFF8) == 0x4E58:
            return 12
        if (op & 0xFF80) == 0x4E80:
            n = _JMP7.get(ry, 10) if my == 7 else _JMP.get(my, 8)
            return n if op & 0x40 else n + 8
        if (op & 0xFFF8) in (0x4840, 0x4880, 0x48C0):
            return 4
        if (op & 0xFB80) == 0x4880:
            count = bin(w(rom, a + 2)).count("1")
            base = ea(2 if my in (3, 4) else my, ry, 2) + (8 if op & 0x400 else 4)
            return base + count * (8 if op & 0x40 else 4)
        if (op & 0xF1C0) == 0x41C0:
            return {2: 4, 5: 8, 6: 12, 7: {0: 8, 1: 12, 2: 8, 3: 12}.get(ry, 4)}.get(my, 4)
        if (op & 0xFFC0) == 0x4840:
            return {2: 12, 5: 16, 6: 20, 7: {0: 16, 1: 20, 2: 16, 3: 20}.get(ry, 12)}.get(my, 12)
        if (op & 0xFFC0) == 0x40C0:
            return 6 if my == 0 else 8 + ea(my, ry, 2)
        if (op & 0xFFC0) in (0x44C0, 0x46C0):
            return 12 + ea(my, ry, 2)
        if (op & 0xFFC0) == 0x4800:
            return 6 if my == 0 else 8 + ea(my, ry, 1)
        if (op & 0xFFC0) == 0x4AC0:
            return 4 if my == 0 else 10 + ea(my, ry, 1)
        if (op & 0xFF00) == 0x4A00:
            return 4 + ea(my, ry, size)
        if my == 0:
            return 6 if size == 4 else 4
        return (12 if size == 4 else 8) + ea(my, ry, size)
    if line == 5:
        if ssz == 3:
            if my == 1:
                return 10
            return 5 if my == 0 else 8 + ea(my, ry, 1)
        if my == 1:
            return 8
        if my == 0:
            return 8 if size == 4 else 4
        return (12 if size == 4 else 8) + ea(my, ry, size)
    if line == 6:
        return 18 if (op & 0xFF00) == 0x6100 else 10
    if line == 7:
        return 4
    if line in (8, 0xC):
        if ssz == 3:
            n = (54 if op & 0x100 else 50) if line == 0xC else (140 if op & 0x100 else 110)
            return n + ea(my, ry, 2)
        if (op & 0x1F0) == 0x100:
            return 18 if op & 8 else 6
        if line == 0xC and (op & 0x1F8) in (0x140, 0x148, 0x188):
            return 6
        return _alu(op, my, ry, size)
    if line in (9, 0xD):
        if ssz == 3:
            if op & 0x100:
                return (8 if my < 2 or (my == 7 and ry == 4) else 6) + ea(my, ry, 4)
            return 8 + ea(my, ry, 2)
        if (op & 0x130) == 0x100:
            return (30 if size == 4 else 18) if op & 8 else (8 if size == 4 else 4)
        return _alu(op, my, ry, size)
    if line == 0xB:
        if ssz == 3:
            return 6 + ea(my, ry, 4 if op & 0x100 else 2)
        if op & 0x100:
            if my == 1:
                return 20 if size == 4 else 12
            if my == 0:
                return 8 if size == 4 else 4
            return (12 if size == 4 else 8) + ea(my, ry, size)
        return (6 if size == 4 else 4) + ea(my, ry, size)
    if line == 0xE:
        if ssz == 3:
            return 8 + ea(my, ry, 2)
        count = 4 if op & 0x20 else (rx or 8)
        return (8 if size == 4 else 6) + 2 * count
    return 4


def ssz_mode(op):
    return (op >> 6) & 7


def _alu(op, my, ry, size):
    if op & 0x100:
        return (12 if size == 4 else 8) + ea(my, ry, size)
    if size != 4:
        return 4 + ea(my, ry, size)
    return (8 if my < 2 or (my == 7 and ry == 4) else 6) + ea(my, ry, 4)
