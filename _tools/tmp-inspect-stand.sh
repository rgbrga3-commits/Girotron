#!/bin/sh
# Inspeciona a arvore MINIX: fontes do monitor e receita de build.
set -eu
S=/root/minix-src/sys/arch/i386/stand
echo "=== dirs"
ls -d "$S" "$S/boot" "$S/lib" 2>&1
echo "=== boot/Makefile"
grep -n -e '^PROG' -e '^SRCS' -e 'BINDIR' -e 'nextboot' -e 'boot2' "$S/boot/Makefile" 2>&1 | head -25
echo "=== fontes com nextboot (arvore)"
printf 'biosnextboot.S nextboot=%s\n' "$(grep -c nextboot "$S/lib/biosnextboot.S" 2>/dev/null)"
printf 'boot2.c command_nextboot=%s\n' "$(grep -c command_nextboot "$S/boot/boot2.c" 2>/dev/null)"
printf 'lib/Makefile biosnextboot=%s\n' "$(grep -c biosnextboot "$S/lib/Makefile" 2>/dev/null)"
echo "=== obj existente"
ls -l /root/obj.i386/sys/arch/i386/stand/boot/boot 2>&1 | head -3