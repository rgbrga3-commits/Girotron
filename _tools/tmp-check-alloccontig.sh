#!/bin/sh
# Quem chama alloc_contig no framework de audio e com que ABI?
A=/root/minix-nonpae-fix-ps2/minix
echo "== alloc_contig no audio_fw =="
grep -rn 'alloc_contig' "$A/lib/libaudiodriver/"*.c | head -10
echo "== implementacao de alloc_contig =="
grep -rn 'alloc_contig' "$A/lib/libsys/"*.c "$A/lib/libminc/"*.c 2>/dev/null | head -10
echo "== assinatura em syslib.h =="
grep -n 'alloc_contig' "$A/include/minix/syslib.h" | head -5
echo "== a libaudiodriver do destdir usa phys_bytes de 8? =="
O=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin/i586-elf32-minix-objdump
"$O" -d /root/obj.i386/destdir.i386/usr/lib/libaudiodriver.a 2>/dev/null | awk '
/^[0-9a-f]+ <drv_init>:/{show=1} show{print; n++} n>25{exit}' | head -30