#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
sed -n '228,265p' mnx_eth.c
echo '=== 296-320 ==='
sed -n '296,320p' mnx_eth.c