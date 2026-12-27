#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results || exit 1
echo "=== AHCI trace no despejo (distintas)"
strings -a ahman3-ram.bin | grep -e "ahci: intr" -e "ahci: timeout" -e "ahci: devcheck" -e "ahci: connect" -e "ahci: identify" -e "ahci: id " -e "ahci: open" -e "ahci: init" -e "ahci: porta" | sort -u | head -100
echo "=== RC veredito (timestamp 22:1x-22:2x)"
strings -a ahman3-ram.bin | grep -e "2026-12-12T22:1" -e "2026-12-12T22:2" | grep -e "ahci" -e "at_wini" -e "particoes" -e "HDC" | sort -u | head -40
echo "=== gig: fim"
