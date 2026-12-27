#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
sed -n '100,120p' inet.c
echo '== ip_panic macro =='
grep -rn 'define ip_panic' . | head -3
grep -rn 'define ip_panic' -A3 generic/*.h proto.h 2>/dev/null | head -8