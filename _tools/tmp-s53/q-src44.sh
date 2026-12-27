#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
sed -n '64,100p' inet.c
echo '== ip_panic/panic defs =='
grep -rn 'ip_panic\|ip_warning' generic/ip_int.h include/*.h 2>/dev/null | head -6