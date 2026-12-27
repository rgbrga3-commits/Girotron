#!/bin/sh
P=/root/minix-src/minix/fs/procfs
echo "=== pid.c: formato do stat (buf_printf) ==="
grep -n "buf_printf" "$P/pid.c" | head -30
sed -n '100,200p' "$P/pid.c"
echo
echo "=== desktop: procs_refresh actual ==="
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
sed -n '/static void procs_refresh/,/^}/p' "$F" | head -60
echo
echo "=== winsize/TIOCGWINSZ na arvore ==="
grep -rn "TIOCGWINSZ\|winsize\|ioctl.*TIOC" /root/minix-src/minix/include 2>/dev/null | head -20
grep -rn "SCROLL.*1049\|1049h\|alternate" /root/minix-src/minix 2>/dev/null | head -20
echo "=== FIM CPU MAP ==="
