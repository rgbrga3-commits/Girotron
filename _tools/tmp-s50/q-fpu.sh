#!/bin/bash
grep -rn 'FPU_XSAVE_SIZE' /root/minix-nonpae-fix-ps2/minix 2>/dev/null | head -10
echo '== sysroot =='
grep -rn 'FPU_XSAVE_SIZE' /root/minix-src/obj/destdir.i386/include 2>/dev/null | head -5
echo '== minix-src tree =='
grep -rn 'FPU_XSAVE_SIZE' /root/minix-src/minix/include /root/minix-src/minix/kernel 2>/dev/null | head -5