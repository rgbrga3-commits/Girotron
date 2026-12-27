#!/bin/bash
# Sondas de leitura (temporario): eolite_list_key, teclas e tamanhos.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
{
  echo "##### eolite_list_key 6956-7158"
  sed -n '6956,7158p' "$F"
  echo "##### constantes e teclas"
  grep -n "EOLITE_TEXT_MAX\|EOLITE_COPY_BUFFER\|EOLITE_PATH_MAX\|eolite_text\[\|eolite_text_length" "$F" | head -40
  echo "##### INPUT_KEY_* (definicoes)"
  grep -n "define INPUT_KEY_\|INPUT_KEY_PGUP\|INPUT_KEY_PGDN\|INPUT_KEY_HOME\|INPUT_KEY_END" "$F" | head -40
  echo "##### eolite_text em app_window"
  grep -n "eolite_text\[" "$F" | head -20
} > "$P/_tools/tmp-e5.txt" 2>&1
echo ok