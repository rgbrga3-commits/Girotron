#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169 || exit 1
sed -n '255,300p' rtl8169.c
echo '== includes =='
sed -n '1,35p' rtl8169.c | grep -n include