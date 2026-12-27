#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
grep -n 'ip_panic' mnx_eth.c generic/eth.c sr.c | head -30