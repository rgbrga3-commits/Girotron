#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '=== inet.c 220-250 ==='
sed -n '220,250p' net/inet/inet.c
echo '=== libsys/panic.c ==='
cat lib/libsys/panic.c