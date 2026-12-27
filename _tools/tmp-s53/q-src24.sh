#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
grep -n 'priv\b' proc.c | head -20
echo '== get_priv =='
grep -rn 'get_priv' *.c system/*.c | head