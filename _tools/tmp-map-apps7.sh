#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== chamadas llm_poll ==="
grep -n "llm_poll()" "$F"
echo
echo "=== contexto da(s) chamada(s) ==="
sed -n '16200,16260p' "$F"
echo "=== FIM7 ==="
