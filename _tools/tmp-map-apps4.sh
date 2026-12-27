#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== eolite_enter (corpo) ==="
LN=$(grep -n "^static void eolite_enter" "$F" | head -1 | cut -d: -f1)
echo "linha $LN"
sed -n "${LN},$((LN+130))p" "$F"
echo
echo "=== switch draw por app ==="
grep -n "APP_TERMINAL:\|APP_FILES:\|APP_PLAYER:\|APP_LLM:\|APP_STORAGE:\|APP_MEMORY:\|APP_HOME:" "$F" | head -40
echo
echo "=== llm_start_list / llm_poll (corpos) ==="
for fn in llm_start_list llm_poll llm_key; do
  LN=$(grep -n "static.*$fn" "$F" | head -1 | cut -d: -f1)
  echo "--- $fn (linha $LN) ---"
  sed -n "${LN},$((LN+70))p" "$F"
done
echo "=== FIM4 ==="
