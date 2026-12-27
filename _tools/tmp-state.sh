#!/bin/bash
echo "=== qemu"
pgrep -af qemu-system-i386 | head -2
echo "=== presos"
pgrep -af "strings|tmp-extract" | head -5
echo "=== serie pristine (ultimas linhas ahci/at_wini)"
grep -n -e ahci -e at_wini -e particoes /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/ahpris1.serial.log 2>/dev/null | tail -15
echo "=== fim"
