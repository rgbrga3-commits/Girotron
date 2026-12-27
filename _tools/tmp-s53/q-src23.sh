#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
ls *.c
echo '== proc_init / init_proc =='
grep -rn 'init_proc\|alloc_proc' *.c system/*.c | head