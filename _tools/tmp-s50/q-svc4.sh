#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
ls -l parse.c parse.o 2>/dev/null
ls -l /root/obj.i386-nonpae/minix/commands/service/ | head
touch parse.c
/root/obj.i386-nonpae/nbmake-i386 > /tmp/svc-build.log 2>&1
echo "BUILD-RC=$?"
tail -4 /tmp/svc-build.log
ls -l /root/obj.i386-nonpae/minix/commands/service/service
sha256sum /root/obj.i386-nonpae/minix/commands/service/service
B=/root/obj.i386-nonpae/minix/commands/service/service
off=$(grep -aob PRIVCTL $B | head -1 | cut -d: -f1)
dd if=$B bs=1 skip=$((off-1)) count=64 2>/dev/null | od -c | head -6