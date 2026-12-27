#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== eolite_enter DEFINICAO (segunda ocorrencia) ==="
grep -n "eolite_enter(struct app_window \*window, int slot)$" "$F"
grep -n "^static void eolite_enter" "$F"
LN=$(grep -n "^static void eolite_enter(struct app_window \*window, int slot)$" "$F" | head -1 | cut -d: -f1)
echo "def linha $LN"
sed -n "${LN},$((LN+110))p" "$F"
echo
echo "=== switch draw APP_* ==="
grep -n "case APP_" "$F" | head -40
echo
echo "=== llm_start_list DEFINICAO ==="
LN2=$(grep -n "^static void llm_start_list" "$F" | head -1 | cut -d: -f1)
echo "linha $LN2"
sed -n "${LN2},$((LN2+75))p" "$F"
echo "=== FIM5 ==="
