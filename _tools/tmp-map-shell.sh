#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== catalogo / enum ==="
grep -n "enum app_kind" -A 16 "$F" | head -22
grep -n "app_catalog\[APP_KIND_COUNT\]" -A 12 "$F" | head -16
echo
echo "=== console: definicoes e poll ==="
grep -n "static.*console_\|console_poll\|console_run\|console_reset\|draw_terminal" "$F" | head -40
echo
echo "=== handle_key: ramos por app (amostra) ==="
grep -n "windows\[active_window\].app ==" "$F" | head -30
echo
echo "=== draw switch ==="
grep -n "case APP_" "$F" | head -20
echo
echo "=== cor fg/bg helpers ==="
grep -n "static uint32_t rgb(" -A 3 "$F" | head -10
grep -n "PALETA\|0x1B\|ANSI\|ansi" "$F" | head -20
echo "=== FIM SHELL MAP ==="
