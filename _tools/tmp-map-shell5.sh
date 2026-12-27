#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== modificadores globais ==="
grep -n "ctrl_down\|shift_down\|alt_down\|altgr_down" "$F" | head -50
echo
echo "=== codigos INPUT_KEY usados (amostra) ==="
grep -o "INPUT_KEY_[A-Z0-9_]*" "$F" | sort -u | head -120
echo
echo "=== clipboard path ==="
grep -n "CLIPBOARD_PATH\|clipboard.*txt" "$F" | head -30
echo
echo "=== console_poll corpo ==="
sed -n '7385,7445p' "$F"
echo
echo "=== llm_event_char corpo ==="
LN=$(grep -n "^static char llm_event_char" "$F" | head -1 | cut -d: -f1)
echo "linha $LN"
sed -n "${LN},$((LN+80))p" "$F"
echo "=== FIM MAP5 ==="
