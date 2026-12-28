#!/usr/bin/env python3
"""Validate Android ELF architecture and 16 KB alignment for ARM64 binaries."""
import re
import subprocess
import sys

if len(sys.argv) < 2:
    raise SystemExit("usage: check_android_elf.py ELF...")

for path in sys.argv[1:]:
    header = subprocess.check_output(["readelf", "-h", path], text=True)
    machine_line = next((line for line in header.splitlines() if "Machine:" in line), "")
    if not machine_line:
        raise SystemExit(f"{path}: ELF machine field missing")
    expected = "AArch64" if ("arm64" in path or "/lib64/" in path) else "ARM"
    if expected not in machine_line:
        raise SystemExit(f"{path}: expected {expected} ELF, got {machine_line.strip()}")

    if "effect_rysound" in path:
        symbols = subprocess.check_output(["readelf", "--dyn-syms", "-W", path], text=True)
        if not re.search(r"\bGLOBAL\s+DEFAULT\s+\d+\s+AELI$", symbols, re.MULTILINE):
            raise SystemExit(f"{path}: exported AudioEffect factory symbol AELI missing")
        print(f"{path}: exported AELI factory symbol PASS")

    if expected == "AArch64":
        output = subprocess.check_output(["readelf", "-lW", path], text=True)
        loads = [line for line in output.splitlines() if line.lstrip().startswith("LOAD")]
        if not loads:
            raise SystemExit(f"{path}: no ELF LOAD segments found")
        alignments = []
        for line in loads:
            fields = line.split()
            try:
                alignments.append(int(fields[-1], 16))
            except (ValueError, IndexError):
                raise SystemExit(f"{path}: cannot parse LOAD alignment: {line}")
        if any(value < 0x4000 for value in alignments):
            raise SystemExit(f"{path}: LOAD alignment below 16 KB: {alignments}")
        print(f"{path}: AArch64 + 16 KB LOAD alignment PASS")
    else:
        print(f"{path}: ARMv7 ELF architecture PASS")
