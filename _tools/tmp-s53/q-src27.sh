#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'USR_\|PRIV_ID' kernel/*.c kernel/system/*.c kernel/arch/i386/*.c | head -20
echo '== table.c =='
grep -n 'priv' kernel/table.c | head