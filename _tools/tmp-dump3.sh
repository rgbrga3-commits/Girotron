#!/bin/bash
# Sondas de leitura (temporario): Eolita - abrir ficheiro / associacoes / preview.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
cd "$P" || exit 1
{
  echo "== funcoes eolite (grep) =="
  grep -n "^static.*eolite\|^static.*assoc" "$F" | sed -n '1,200p'
} > "$P/_tools/tmp-dump5.txt" 2>&1
echo ok