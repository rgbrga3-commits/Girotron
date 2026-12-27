#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -n 'USER_PRIV_ID' kernel/*.c kernel/system/*.c kernel/arch/i386/*.c | head -20
echo '== priv.h 55-80 =='
sed -n '55,80p' include/minix/priv.h