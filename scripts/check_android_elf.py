#!/usr/bin/env python3
"""Check that ARM64 ELF load segments support 16 KB Android page devices."""
import re
import subprocess
import sys

if len(sys.argv) < 2:
    raise SystemExit("usage: check_android_elf.py ELF...")
for path in sys.argv[1:]:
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
    print(f"{path}: 16 KB LOAD alignment PASS")
