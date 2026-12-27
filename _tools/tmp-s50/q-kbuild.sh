#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
/root/obj.i386-nonpae/nbmake-i386 > /tmp/kernel-build.log 2>&1
rc=$?
echo "BUILD-RC=$rc"
tail -6 /tmp/kernel-build.log
ls -l /root/obj.i386-nonpae/minix/kernel/kernel
D=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin
$D/i586-elf32-minix-strip -o /tmp/k53.stripped /root/obj.i386-nonpae/minix/kernel/kernel
ls -l /tmp/k53.stripped
sha256sum /tmp/k53.stripped
strings /tmp/k53.stripped | grep -c "denied request"
strings /tmp/k53.stripped | grep "denied request" | head -3