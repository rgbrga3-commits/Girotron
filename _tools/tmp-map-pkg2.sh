#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== CONSOLE_TOOL_PKGIN: enum + spawn + recognise ==="
grep -n "CONSOLE_TOOL_PKGIN\|console_tool_spawn\|console_tool_recognise\|gpkgin_main" "$F" | head -30
echo
sed -n '8505,8560p' "$F"
echo
echo "=== shell_launch_line: classificacao actual ==="
sed -n '/static int shell_launch_line/,/^}/p' "$F" | head -60
echo
echo "=== girotron_pkg.h ==="
cat "$P/minix/commands/girotron/girotron_pkg.h"
echo "=== FIM PKG MAP2 ==="
