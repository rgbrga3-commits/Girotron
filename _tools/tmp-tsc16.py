#!/usr/bin/env python3
"""S44L: aumenta o buffer do GET_CPUINFO para 16 entradas (256 bytes).

Sirva para testar se o kernel copia mais de 4 * 16 = 64 bytes (o que faria o
sys_getinfo devolver E2BIG com val_len=64 e o tsc_calibrate falhar).
"""
from pathlib import Path

p = Path("/root/minix-src/minix/lib/libsys/arch/i386/tsc_util.c")
t = p.read_text()
old = "#define CONFIG_MAX_CPUS 16\n"
old4 = "#define CONFIG_MAX_CPUS 4\n"
if old4 in t:
    t = t.replace(old4, old, 1)
    p.write_text(t)
    print("CONFIG_MAX_CPUS 4 -> 16")
elif old in t:
    print("ja' esta' 16")
else:
    raise SystemExit("nao encontrei o define")
