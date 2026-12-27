#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'USR_F' kernel | head -10
echo '== arch_init / priv init =='
grep -rn 's_k_call_mask' kernel/arch/i386/*.c kernel/main.c | head
echo '== proc_init? =='
grep -rn 'priv\[' kernel/main.c | head -20