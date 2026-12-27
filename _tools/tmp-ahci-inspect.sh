#!/bin/bash
A=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c
echo "=== bdr_read / transfer / part entries"
grep -n "bdr_read\|bdr_transfer\|bdr_part\|ahci_read\|get_part_table\|MINOR_d0p0s0\|NR_MINORS\|DEV_PER_DRIVE" "$A" | head -50
echo "=== drvlib get_part_table"
sed -n '136,230p' /root/minix-src/minix/lib/libblockdriver/drvlib.c
