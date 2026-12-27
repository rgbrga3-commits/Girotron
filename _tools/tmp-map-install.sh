#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== open_window / dock_open_app ==="
grep -n "static int open_window\|static void dock_open_app\|dock_menu_symbol\|dock_letter_rows" "$F" | head -30
sed -n '/static void dock_open_app/,/^}/p' "$F" | head -60
echo
echo "=== status_refresh / procs_refresh actuais ==="
grep -n "static void status_refresh\|static void procs_refresh\|static void draw_status\|static void draw_procs" "$F"
sed -n '/static void status_refresh/,/^}/p' "$F" | head -30
sed -n '/static void procs_refresh/,/^}/p' "$F" | head -15
echo
echo "=== desktop icons (atalhos no ambiente) ==="
grep -n "desktop_icons_rescan\|DESKTOP_ICON_DIR\|desktop_open_folder\|\.origem" "$F" | head -30
echo "=== FIM INSTALL MAP ==="
