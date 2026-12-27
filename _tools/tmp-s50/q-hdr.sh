#!/bin/bash
echo '== onde esta o sc_fpu_xsave_ext na arvore =='
grep -rln 'sc_fpu_xsave_ext' /root/minix-nonpae-fix-ps2/minix/include | head
echo '== no sysroot =='
grep -rln 'sc_fpu_xsave_ext' /root/minix-src/obj/destdir.i386/usr/include 2>/dev/null | head
echo '== ficheiros do include/arch/i386/include =='
ls /root/minix-nonpae-fix-ps2/minix/include/arch/i386/include | head -30