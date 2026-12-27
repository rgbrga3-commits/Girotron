#!/bin/sh
P=/root/minix-src/minix/fs/procfs
echo "=== root.c: ficheiros servidos ==="
grep -n "meminfo\|\"stat\"\|cpuinfo\|pci" "$P/root.c" 2>/dev/null | head -40
echo "--- root.c (trecho) ---"
sed -n '1,140p' "$P/root.c" 2>/dev/null
echo
echo "=== pid.c: campos do /proc/<pid>/stat ==="
grep -n "buf_printf\|utime\|stime\|rss\|vsize\|comm" "$P/pid.c" 2>/dev/null | head -60
sed -n '120,260p' "$P/pid.c" 2>/dev/null
echo "=== FIM LIVE3 ==="
