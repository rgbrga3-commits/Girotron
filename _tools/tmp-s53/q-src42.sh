#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
grep -n 'DL_CONF_REPLY' -A 25 mnx_eth.c | head -50