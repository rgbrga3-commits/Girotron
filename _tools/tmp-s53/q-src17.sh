#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169 || exit 1
sed -n '394,430p' rtl8169.c