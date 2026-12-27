#!/bin/sh
I=/root/minix-nonpae-fix-ps2/minix/include/minix
echo "== _taskcall =="
grep -rn '_taskcall' "$I/syslib.h" "$I/ipc.h" | head -5
echo "== phaddr em ipc.h =="
grep -n 'phaddr' "$I/ipc.h" | head -8
echo "== map_phys em vm.h =="
grep -n 'map_phys' "$I/vm.h" | head -8