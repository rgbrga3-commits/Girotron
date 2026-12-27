#!/bin/sh
# Onde e' que o MINIX (rc original) arranca o devman e monta /sys, /proc?
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
echo "=== quem arranca /service/devman ==="
grep -rn "service/devman\|service up.*devman" --include='*' minix/ 2>/dev/null | grep -v '\.o:' | head -20
echo "=== quem monta devman/sysfs ou /sys ==="
grep -rn "devman  */sys\|sysfs  */sys\|mount.*-t devman" minix/ 2>/dev/null | head -20
echo "=== quem arranca procfs ==="
grep -rn "service/procfs\|-t procfs" minix/ 2>/dev/null | head -20
echo "=== ficheiros rc disponiveis no repo ==="
find minix -name 'rc*' -not -path '*/upstream*' 2>/dev/null | head -20
