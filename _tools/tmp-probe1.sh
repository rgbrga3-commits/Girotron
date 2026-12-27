#!/bin/bash
# Sonda de leitura para o pedido de ajustes cosmeticos (temporario).
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
O=$P/_tools/tmp-probe1.txt
{
  echo "== startup_sound =="
  grep -n "startup_sound\|player_startup" "$F" | head -20
  echo "== png/jpg/gif =="
  grep -n "png\|jpg\|jpeg\|gif" "$F" | head -30
  echo "== viewer/ver/F3 =="
  grep -n "viewer\|eolite_view\|EOLITE_VIEW\|EOLITE_KEY_F3\|KEY_F3\|case 61\|ver arquivo\|VER" "$F" | head -40
  echo "== shell defs =="
  grep -n "^static.*shell" "$F" | head -60
} > "$O" 2>&1
echo "feito: $(wc -l < "$O") linhas"
