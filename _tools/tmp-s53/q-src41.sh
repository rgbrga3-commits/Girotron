#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'sys_exit(' --include='*.c' --include='*.h' . | grep -v 'sys_exit\.c' | head -20