#!/bin/bash
S=/root/minix-src
echo "=== 1) outb/kprintf em drivers.h"
grep -n -e "sys_outb" -e "define outb" -e "kprintf" -e "sys_kprintf" "$S/minix/include/minix/drivers.h" 2>/dev/null | head -20
grep -rn -e "define outb" -e "sys_kprintf" "$S/minix/include/" 2>/dev/null | head -20
echo "=== 2) alarm na libblockdriver"
grep -rn -e "bdr_alarm" -e "SEF_CP_ALARM" -e "alarm" "$S/minix/lib/libblockdriver/" "$S/minix/include/minix/blockdriver_mt.h" 2>/dev/null | head -30
echo "=== 3) stanzas system.conf: ahci / at_wini / tty"
awk '/^service ahci/,/^};/' "$S/etc/system.conf" 2>/dev/null
echo "---"
awk '/^service at_wini/,/^};/' "$S/etc/system.conf" 2>/dev/null
echo "---"
awk '/^service tty/,/^};/' "$S/etc/system.conf" 2>/dev/null | head -25
echo "=== 4) quem usa sys_outb/kprintf em drivers"
grep -rln -e "sys_kprintf" -e "kprintf(" "$S/minix/drivers/storage/" 2>/dev/null | head
grep -rn "kprintf" "$S/minix/drivers/storage/at_wini/"*.c 2>/dev/null | head -5
echo "=== fim"
