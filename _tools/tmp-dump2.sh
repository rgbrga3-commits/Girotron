#!/bin/bash
# Sondas de leitura (temporario) - Eolita PREVIEW e imagens.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
cd "$P" || exit 1
{
  echo "== PREVIEW no desktop =="
  grep -n "EOLITE_MODE_PREVIEW\|eolite_preview\|preview" "$F" | head -60
  echo "== EOLITE_TBTN_VIEW =="
  grep -n "EOLITE_TBTN_VIEW" "$F" | head -30
  echo "== abrir ficheiro / open com =="
  grep -n "girotron_player\|player_launch\|eolite_open\|eolite_run_selected\|eolite_activate" "$F" | head -40
} > "$P/_tools/tmp-dump4.txt" 2>&1
echo ok