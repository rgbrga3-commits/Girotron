#!/bin/bash
ls /root/minix-src-nonpae 2>/dev/null | head
ls /root/minix-src-nonpae/minix/kernel/*.o 2>/dev/null | head -3
find /root/minix-src-nonpae -maxdepth 4 -name kernel -type f 2>/dev/null | head
find /root/minix-nonpae-fix-ps2 -maxdepth 4 -name kernel -type f 2>/dev/null | head
echo '== NR_PROCS nas arvores =='
grep -rn 'define NR_PROCS' /root/minix-nonpae-fix-ps2/minix/kernel/config.h /root/minix-nonpae-fix-ps2/minix/include/minix/config.h 2>/dev/null | head