#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results || exit 1
echo "=== TODAS as linhas ahci: (distintas, max 200)"
strings -a ahman3-ram.bin | grep -e "ahci:" | sort -u | head -200
echo "=== erros dd/probe do rc"
strings -a ahman3-ram.bin | grep -e "GiroTron: dd" -e "cannot open" -e "No such device" -e "Device not configured" | sort -u | head -40
echo "=== fim"
