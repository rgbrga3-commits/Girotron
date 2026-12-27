#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169 || exit 1
echo '== panic/exit no rtl8169 =='
grep -n 'panic(\|exit(' rtl8169.c | head -20
echo '== sem placa / ENXIO =='
grep -n 'sem placa' -B 12 -A 6 rtl8169.c | head -60