#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== eolite_enter (def, com assoc) ==="
LN=$(grep -n "^static void eolite_enter(struct app_window \*window, int slot)$" "$F" | head -1 | cut -d: -f1)
echo "linha $LN"
sed -n "${LN},$((LN+55))p" "$F"
echo
echo "=== open_window APP_FILES / APP_SHELL ==="
grep -n "if (app == APP_FILES)\|if (app == APP_SHELL)\|shell_reset\|eolite_scan_sources\|eolite_open_source" "$F" | head -25
echo
echo "=== console_run: assinatura + eolita/sonda ==="
grep -n "^static void console_run" "$F"
sed -n '8762,8835p' "$F"
echo
echo "=== shell_run / shell_feed (cabecalhos) ==="
grep -n "^static void shell_run\|^static void shell_feed\|^static void shell_reset" "$F"
echo "=== FIM LAUNCH MAP ==="
