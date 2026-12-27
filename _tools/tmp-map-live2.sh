#!/bin/sh
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "=== shell_feed/COMMIT ==="
grep -n "shell_commit_line\|shell_feed(\|shell_scroll_up\|shell_hist_line" "$F" | head -40
echo
echo "=== console_read_output ==="
sed -n '/static int console_read_output/,/^}/p' "$F" | head -70
echo
echo "=== desktop_reboot* ==="
grep -n "desktop_reboot" "$F" | head -20
sed -n '/static int desktop_reboot(int/,/^}/p' "$F" | head -80
echo
echo "=== open_window STATUS/PROCS auto ==="
grep -n "APP_STATUS\|APP_PROCS" "$F" | head -40
echo
echo "=== procfs formatos (arvore) ==="
P=/root/minix-src/minix/fs/procfs
ls "$P" 2>/dev/null
echo "--- meminfo ---"
sed -n '1,120p' "$P/meminfo.c" 2>/dev/null
echo "--- stat (root) ---"
sed -n '1,160p' "$P/stat.c" 2>/dev/null
echo "--- pid stat/comm ---"
grep -n "comm\|utime\|stime\|rss\|vsize" "$P/pid.c" 2>/dev/null | head -60
echo "=== FIM MAP LIVE2 ==="
