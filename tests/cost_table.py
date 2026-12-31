"""Print the translator's cost of every valid 68000 opcode."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from recompiler.cycles import cost
from recompiler.m68k import decode

for op in range(65536):
    image = op.to_bytes(2, "big") + b"\x5a\x5a" + bytes(12)
    if decode(image, 0):
        print(op, cost(image, 0))
