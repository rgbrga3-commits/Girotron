#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet
tail -6 /tmp/inet-build.log
ls -l inet 2>/dev/null || echo 'sem inet ainda'
pgrep -f nbmake-i386 | head -3