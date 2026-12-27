#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
F=minix/commands/girotron/girotron_desktop.c
echo "=== iter= / desktop loop / heartbeat"
grep -n -E "iter=|desktop loop|desktop heartbeat|tick50" "$F" | head -30
echo "=== poll / boot log read no ciclo"
grep -n -E "sonda_child_poll|eolite_diag_poll|desktop_boot_log|boot_log_reload|terminal_dump|read_boot|boot_log_feed" "$F" | head -40