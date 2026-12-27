#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
sed -n '95,130p' system.c
echo '== SYS_BASIC_CALLS =='
grep -rn 'SYS_BASIC_CALLS' ../include/minix/ipc.h ../include/minix/com.h ../include/minix/const.h 2>/dev/null | head
grep -rn 'define SYS_BASIC_CALLS' -A6 ../include/minix/*.h | head -20