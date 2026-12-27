#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands || exit 1
ls | tr '\n' ' '
echo
cd hostaddr 2>/dev/null || exit 0
echo '== hostaddr =='
ls
head -40 hostaddr.c
echo '== sef/exit =='
grep -n 'sef\|exit(\|panic\|_exit' hostaddr.c | head -20