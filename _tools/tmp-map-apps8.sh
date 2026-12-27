#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== local exacto de eolite_enter definicao ==="
grep -n "^static void eolite_enter(struct app_window" "$F"
LN=$(grep -n "^static void eolite_enter(struct app_window \*window, int slot)$" "$F" | head -1 | cut -d: -f1)
echo "linha $LN"
sed -n "${LN},$((LN+25))p" "$F"
echo
echo "=== fim do ficheiro: marcador para append ==="
tail -n 12 "$F"
echo "=== total linhas ==="
wc -l "$F"
echo "=== FIM8 ==="
