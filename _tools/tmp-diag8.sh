#!/bin/bash
S=/root/minix-src
echo "=== como at_wini/pci fazem printf/log"
grep -n -e "printf" -e "syslog" -e "kprintf" "$S/minix/drivers/storage/at_wini/at_wini.c" 2>/dev/null | head -10
grep -rn -e "syslog" -e "log(" "$S/minix/drivers/pci/"*.c 2>/dev/null | head -10
echo "=== canal de log do kernel para servicos"
grep -rn -e "sys_log" -e "SYSLOG" -e "kputc" "$S/minix/include/minix/syslib.h" "$S/minix/include/minix/drivers.h" 2>/dev/null | head -15
echo "=== fim"
