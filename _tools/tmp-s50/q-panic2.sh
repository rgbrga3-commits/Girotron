#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
echo '== ip_panic =='
grep -rn 'ip_panic' generic/*.c *.c | head -20
echo '== DL_CONF_REPLY =='
grep -rn 'DL_CONF_REPLY' generic/*.c *.c | head
echo '== mnx_eth dl_conf reply =='
grep -n 'EPF_GOT_ADDR\|dl_conf' mnx_eth.c | head -30