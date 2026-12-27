#!/bin/bash
S=/root/minix-src
echo "=== alarm na libblockdriver"
grep -rn -e "bdr_alarm" -e "SEF_CP_ALARM" "$S/minix/lib/libblockdriver/driver_mt.c" "$S/minix/include/minix/blockdriver_mt.h" 2>/dev/null | head -20
echo "=== outb/kprintf nos headers"
grep -rn -e "sys_outb" -e "kprintf" "$S/minix/include/minix/drivers.h" "$S/minix/include/minix/syslib.h" 2>/dev/null | head -20
echo "=== stanza ahci"
sed -n '/^service ahci$/,/^};/p' "$S/etc/system.conf" 2>/dev/null | head -30
echo "=== fim"
