#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
grep -n 'denied request' system.c
echo '---'
sed -n "$(grep -n 'denied request' system.c | head -1 | cut -d: -f1),+0p" system.c
awk 'NR>=1 && /kernel_call_dispatch|denied request/ {print NR": "$0}' system.c | head -20