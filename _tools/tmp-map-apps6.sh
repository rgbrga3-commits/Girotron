#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== ramo APP_LLM no handle_key ==="
grep -n "APP_LLM" "$F" | head -30
echo
echo "=== llm_poll (corpo) ==="
LN=$(grep -n "^static void llm_poll" "$F" | head -1 | cut -d: -f1)
echo "linha $LN"
sed -n "${LN},$((LN+60))p" "$F"
echo
echo "=== fim do ficheiro (ultimas 40 linhas) ==="
tail -n 40 "$F"
echo "=== FIM6 ==="
