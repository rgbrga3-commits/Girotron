#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel/arch/i386 || exit 1
grep -n '#include' arch_system.c | head -25
echo '== linha 55-80 =='
sed -n '55,80p' arch_system.c
echo '== machine/fpu.h no sysroot =='
ls -l /root/minix-src/obj/destdir.i386/include/machine/fpu.h 2>/dev/null
grep -n 'FPU_XSAVE_SIZE\|FPU_XFP_SIZE' /root/minix-src/obj/destdir.i386/include/machine/fpu.h 2>/dev/null | head