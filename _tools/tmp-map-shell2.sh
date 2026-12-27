#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
for spec in "console_run:8762" "console_poll:7385" "draw_terminal:10423" "terminal_key:10330"; do
  echo "=== $spec ==="
  LN=$(echo "$spec" | cut -d: -f2)
  sed -n "${LN},$((LN+85))p" "$F"
  echo
done
echo "=== ramo APP_TERMINAL no handle_key ==="
sed -n '15155,15175p' "$F"
echo
echo "=== linhas totais ==="
wc -l "$F"
echo "=== FIM SHELL MAP2 ==="
