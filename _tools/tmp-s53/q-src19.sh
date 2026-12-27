#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
sed -n '195,240p' kernel/main.c
echo '== USR_KC / SRV_KC usos =='
grep -rn 'USR_KC\|SRV_KC' kernel include | head -20