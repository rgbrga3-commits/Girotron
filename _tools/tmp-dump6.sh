#!/bin/bash
# Sondas de leitura (temporario): funcoes eolite (texto, preview, abrir).
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
{
  grep -n "^static" "$F" | grep -E "eolite_.*(text|preview|view|edit|enter|open|run|launch|click|draw|key)|assoc"
} > "$P/_tools/tmp-dump6.txt" 2>&1
echo ok