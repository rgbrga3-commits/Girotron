#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
/root/obj.i386-nonpae/nbmake-i386 > /tmp/svc-build.log 2>&1
rc=$?
echo "BUILD-RC=$rc"
tail -5 /tmp/svc-build.log
ls -l /root/obj.i386-nonpae/minix/commands/service/service
sha256sum /root/obj.i386-nonpae/minix/commands/service/service
grep -ac EXIT /root/obj.i386-nonpae/minix/commands/service/service