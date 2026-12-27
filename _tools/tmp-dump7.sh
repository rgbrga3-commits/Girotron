#!/bin/bash
# Sondas de leitura (temporario): eolite_enter, eolite_draw, eolite_click.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
{
  echo "##### eolite_enter 3279-3420"
  sed -n '3279,3420p' "$F"
  echo "##### eolite_enter 3420,3565"
  sed -n '3420,3565p' "$F"
} > "$P/_tools/tmp-e1.txt" 2>&1
{
  echo "##### eolite_draw 4347-4545"
  sed -n '4347,4545p' "$F"
} > "$P/_tools/tmp-e2.txt" 2>&1
{
  echo "##### eolite_click 4549-4675"
  sed -n '4549,4675p' "$F"
  echo "##### eolite_edit_key 6869-6960"
  sed -n '6869,6960p' "$F"
} > "$P/_tools/tmp-e3.txt" 2>&1
{
  echo "##### eolite_list_key 6956-7160"
  sed -n '6956,7160p' "$F"
  echo "##### eolite_read_text 7846-7935"
  sed -n '7846,7935p' "$F"
} > "$P/_tools/tmp-e4.txt" 2>&1
echo ok