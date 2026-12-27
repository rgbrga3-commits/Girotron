#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet
/root/obj.i386-nonpae/nbmake-i386 > /tmp/inet-build.log 2>&1
rc=$?
echo "BUILD-RC=$rc"
tail -12 /tmp/inet-build.log
ls -l inet 2>/dev/null || echo SEM-INET