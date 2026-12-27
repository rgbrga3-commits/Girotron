#!/bin/bash
S=/root/minix-src
echo "=== driver_mt.c: receive/notificacao"
sed -n '270,330p' "$S/minix/lib/libblockdriver/driver_mt.c"
echo "=== printf buffer: libc minimo"
ls "$S/minix/lib/libc/" 2>/dev/null | head
grep -rn -e "stdout" -e "fflush" "$S/minix/lib/libc/stdio/" 2>/dev/null | head -15
find "$S/minix/lib" -name "*.c" -path "*stdio*" 2>/dev/null | head -10
echo "=== fim"
