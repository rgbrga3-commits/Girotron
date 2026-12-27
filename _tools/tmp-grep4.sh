#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
echo "=== definicoes diag"
grep -n -E "eolite_diag_start|eolite_diag_poll|eolite_diag_child\\(|eolite_key\\(|eolite_refresh\\(" minix/commands/girotron/girotron_desktop.c
echo "=== F5 no eolite (contexto)"
grep -n -B4 -A10 "INPUT_KEY_F5" minix/commands/girotron/girotron_desktop.c | head -90