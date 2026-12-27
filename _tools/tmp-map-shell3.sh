#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== console_run (script/exec) ==="
sed -n '8860,8935p' "$F"
echo
echo "=== draw_terminal (inicio) ==="
sed -n '10423,10520p' "$F"
echo
echo "=== titulo/dimensoes janela (open_window) ==="
grep -n "APP_TERMINAL" "$F" | head -20
echo "=== FIM SHELL MAP3 ==="
