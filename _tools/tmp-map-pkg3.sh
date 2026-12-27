#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== main/dispatch por argv0 no girotron ==="
grep -n "argv\[0\]\|basename\|gpkgin_main\|pkgin" "$P/minix/commands/girotron/girotron.c" | head -60
echo
echo "=== console_tool_recognise (corpo) ==="
sed -n '8574,8640p' "$F"
echo
echo "=== shell: onde classificar pkgin (helpers) ==="
grep -n "shell_is_gui_binary\|shell_prog_exists\|shell_launch_line" "$F" | head -20
echo
echo "=== pkgin_all/cd/sets (o que sao) ==="
head -30 "$P/minix/commands/pkgin_all" 2>/dev/null; head -30 "$P/minix/commands/pkgin_cd" 2>/dev/null
echo "=== FIM PKG MAP3 ==="
