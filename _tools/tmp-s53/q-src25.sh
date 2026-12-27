#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
sed -n '120,160p' proc.c
echo '== init_proc / p_init =='
grep -rn 's_k_call_mask\|->s_flags =' proc.c system.c | head -20