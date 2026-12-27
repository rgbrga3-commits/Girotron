#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '== inet generic/assert.c =='
sed -n '1,80p' net/inet/generic/assert.c
echo '== libsys panic.c =='
sed -n '1,60p' lib/libsys/panic.c 2>/dev/null