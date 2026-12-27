#!/bin/bash
for T in /root/minix-src/minix /root/minix-nonpae-fix-ps2/minix; do
  echo "== $T =="
  grep -rn 'fpu.h' $T/kernel/*.h $T/kernel/arch/i386/*.h $T/include/arch/i386/include/*.h 2>/dev/null | head -8
done
echo '== diff fpu.h =='
diff -q /root/minix-src/minix/include/arch/i386/include/fpu.h /root/minix-nonpae-fix-ps2/minix/include/arch/i386/include/fpu.h