#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169 || exit 1
n=$(grep -n 'sem placa (re_seen' rtl8169.c | head -1 | cut -d: -f1)
sed -n "$((n-25)),$((n+25))p" rtl8169.c