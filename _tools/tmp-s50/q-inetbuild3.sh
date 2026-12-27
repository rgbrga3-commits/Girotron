#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet
nohup /root/obj.i386-nonpae/nbmake-i386 >/tmp/inet-build.log 2>&1 &
echo "arrancou pid=$!"
sleep 20
tail -3 /tmp/inet-build.log
ls -l inet 2>/dev/null || echo 'sem inet ainda'