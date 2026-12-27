#!/bin/bash
S=/root/minix-src
echo "=== libc/sys/write.c"
sed -n '1,80p' "$S/minix/lib/libc/sys/write.c"
echo "=== onde esta o printf"
grep -rln "int printf" "$S/minix/lib/libc/" 2>/dev/null | head -5
grep -rn "printf" "$S/minix/lib/libc/gen/Makefile.inc" 2>/dev/null | head -5
echo "=== stderr/stdout define"
grep -rn -e "define stderr" -e "define stdout" -e "FILE.*stderr" "$S/minix/include/stdio.h" 2>/dev/null | head -10
echo "=== fim"
