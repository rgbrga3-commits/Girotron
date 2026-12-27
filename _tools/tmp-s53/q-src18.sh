#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'DSRV_KC\|NO_C' include/minix/*.h include/*.h 2>/dev/null | head -10
echo '== kernel/main.c 240-265 =='
sed -n '240,265p' kernel/main.c