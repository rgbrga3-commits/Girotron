#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
sed -n '1070,1100p' generic/eth.c
echo '== quem chama a funcao =='
grep -n 'eth_restart\|check_restart\|too many' generic/eth.c mnx_eth.c inet.c sr.c | head -20