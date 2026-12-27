#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
echo '=== mnx_eth.c 283-320 ==='
sed -n '283,320p' mnx_eth.c
echo '=== generic/eth.c 1040-1060 ==='
sed -n '1040,1060p' generic/eth.c
echo '=== generic/eth.c 1086-1112 ==='
sed -n '1086,1112p' generic/eth.c