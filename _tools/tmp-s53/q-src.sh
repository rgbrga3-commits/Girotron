#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'specified endpoint is not alive' include lib servers commands 2>/dev/null | head -5
echo '== 215 =='
grep -rn '215' include/sys/errno.h | head -5
echo '== procfs em system.conf =='
grep -rn 'procfs' etc/system.conf etc/system.conf.d 2>/dev/null | head -5