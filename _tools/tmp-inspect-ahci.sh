#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
for f in /tmp/girotron-hd-ps1ps2.img _tools/test-results/fat16-harness.img _tools/test-results/fat32-harness.img; do
  echo "== $f ($(stat -c%s "$f") bytes)"
  xxd -l 96 "$f" | head -7
  echo "-- MBR partitions:"
  dd if="$f" bs=1 skip=446 count=64 2>/dev/null | xxd
done
echo "=== FUNCOES ahci.c"
grep -n "^static.*(\|^static [a-z].*(\|^[a-z].*(" minix/drivers/storage/ahci/ahci.c | head -80
echo "=== MARCAS GIROTRON NO ahci.c"
grep -n "GIROTRON\|GiroTron\|ahci_trace\|exit(9)\|T2\|T4\|probe\|SIGSEGV-bisect" minix/drivers/storage/ahci/ahci.c | head -80
