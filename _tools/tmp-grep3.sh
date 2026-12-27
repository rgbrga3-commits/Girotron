#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
echo "=== F5 na desktop"
grep -n -E "F5|KEY_F5|K_F5|0x3f|0x3F" minix/commands/girotron/girotron_desktop.c | head -40
echo "=== eolite_scan_sources chamadas"
grep -n "eolite_scan_sources()" minix/commands/girotron/girotron_desktop.c
echo "=== contexto F5 (linhas com eolite_scan_sources e vizinhanca via -B2 -A2)"
grep -n -B3 -A6 "eolite_scan_sources()" minix/commands/girotron/girotron_desktop.c | head -80