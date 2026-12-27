#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
/root/obj.i386-nonpae/nbmake-i386 >/tmp/inet-build.log 2>&1
rc=True
tail -25 /tmp/inet-build.log
echo "rc="
ls -l inet 2>/dev/null
sha256sum inet 2>/dev/null