#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== funcoes eolite_* ==="
grep -n "static.*eolite_\|static void eolite" "$F" | head -80
echo
echo "=== draw_window / switch por app ==="
grep -n "draw_window\|draw_terminal\|draw_eolite\|draw_player\|draw_llm" "$F" | head -50
echo
echo "=== LLM: filho + ficheiro (padrao nao-bloqueante) ==="
grep -n "llm_start_list\|llm_poll\|llm_child\|/tmp/girotron-llm\|ask-file\|girotron_llm" "$F" | head -60
echo
echo "=== struct app_window (campos) ==="
sed -n '330,480p' "$F"
echo "=== FIM3 ==="
