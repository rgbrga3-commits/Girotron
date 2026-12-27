#!/bin/bash
mkdir -p /tmp/kinc/machine
cp /root/minix-nonpae-fix-ps2/minix/include/arch/i386/include/fpu.h /tmp/kinc/machine/fpu.h
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
CPPFLAGS="-I/tmp/kinc" /root/obj.i386-nonpae/nbmake-i386 > /tmp/kernel-build.log 2>&1
rc=$?
echo "BUILD-RC=$rc"
grep -n 'error' /tmp/kernel-build.log | head -8
tail -3 /tmp/kernel-build.log
ls -l /root/obj.i386-nonpae/minix/kernel/kernel