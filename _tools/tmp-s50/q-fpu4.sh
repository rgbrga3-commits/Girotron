#!/bin/bash
for T in /root/minix-src/minix /root/minix-nonpae-fix-ps2/minix; do
  echo "== $T =="
  ls -ld $T/include/machine 2>/dev/null
  ls -l $T/include/machine/fpu.h 2>/dev/null
  ls -l $T/include/arch/i386/include/machine/fpu.h 2>/dev/null
done