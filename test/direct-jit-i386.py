"""AI-authored IA-32 cdecl differential; execute the production SSE2 bytes."""
import os
from pathlib import Path
import random
import shlex
import struct
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_PROT_READ, UC_PROT_EXEC, UC_PROT_WRITE
from unicorn.x86_const import (UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_MXCSR,
                               UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)


def fixtures():
    rng = random.Random(1776)
    for i in range(256):
        ops = []
        for j in range(32):
            a, b, c = (rng.randrange(8) for _ in range(3))
            imm = int(i == 0 or j % 3 == 0)
            if not imm and j % 2:
                c = a
            ops.append(((i + j) % 3, a, b, i if imm else c, imm))
        yield ops


def boxed(values):
    # Independent oracle for wrap.c's NANBOX_32 high-word addition.
    words = struct.unpack("<8Q", struct.pack("<8d", *values))
    return struct.pack("<8Q", *((word + (0xffff << 32)) % (1 << 64) for word in words))


def execute(code, ops):
    image, stack, frame = 0x10000, 0x20000, 0x30000
    machine = Uc(UC_ARCH_X86, UC_MODE_32)
    machine.mem_map(image, 4096, UC_PROT_READ | UC_PROT_EXEC)
    machine.mem_map(stack, 4096, UC_PROT_READ)
    machine.mem_map(frame, 4096, UC_PROT_READ | UC_PROT_WRITE)
    values = [0.0, -0.0, 0.125, -2.5, 1.0, -1.0, 0.25, -0.5]
    machine.mem_write(image, code)
    machine.mem_write(frame, boxed(values))
    machine.mem_write(stack, struct.pack("<II", image + 4095, frame))
    machine.reg_write(UC_X86_REG_ESP, stack)
    machine.reg_write(UC_X86_REG_MXCSR, 0x1f80)
    saved = [UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP]
    for reg in saved:
        machine.reg_write(reg, 0x5a0000 + reg)
    for op, a, b, c, imm in ops:
        x = values[b]
        y = float(c if c < 128 else c - 256) if imm else values[c]
        values[a] = x + y if op == 0 else x - y if op == 1 else x * y
    machine.emu_start(image, image + 4095, count=256)
    assert machine.reg_read(UC_X86_REG_EIP) == image + 4095
    assert machine.reg_read(UC_X86_REG_ESP) == stack + 4
    assert all(machine.reg_read(reg) == 0x5a0000 + reg for reg in saved)
    assert machine.mem_read(frame, 4096) == boxed(values) + bytes(4096 - 64)


if __name__ == "__main__":
    cases = list(fixtures())
    rows = ["32 " + " ".join(str(x) for op in ops for x in op) for ops in cases]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "emit"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c99", "-O2",
                        "-Isrc/include", "test/c/direct-jit-i386.c", "-o", exe], check=True)
        emitted = subprocess.check_output([exe], input="\n".join(rows), text=True).splitlines()
    assert len(emitted) == len(cases)
    for line, ops in zip(emitted, cases):
        execute(bytes.fromhex(line), ops)
    print(f"{len(cases)} IA-32 boxed SSE2 frame and cdecl comparisons passed (Unicorn)")
