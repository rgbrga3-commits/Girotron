#!/bin/bash
S=/root/minix-src
echo "=== printf/write no libc (gen)"
ls "$S/minix/lib/libc/gen/" 2>/dev/null | grep -e printf -e write -e putc | head -20
for f in "$S/minix/lib/libc/gen/printf.c" "$S/minix/lib/libc/gen/write.c" "$S/minix/lib/libc/gen/_write.c"; do
  [ -f "$f" ] && { echo "--- $f"; sed -n '1,60p' "$f"; }
done
echo "=== _write real (arch?)"
find "$S/minix/lib/libc" -iname "*write*" 2>/dev/null | head -10
echo "=== fim"
