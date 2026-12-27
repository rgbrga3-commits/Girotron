#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169 || exit 1
grep -n 'panic\|assert\|exit' rtl8169.c | head -20
echo '== alarm =='
grep -n 'ALARM\|setalarm' -A 12 rtl8169.c | head -40