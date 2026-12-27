#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/lib/libc || exit 1
ls sys | grep -i exit
for f in sys/_exit.c sys/exit.c; do [ -f $f ] && { echo "== $f"; cat $f; }; done
grep -rn 'PM_EXIT' sys/*.c | head