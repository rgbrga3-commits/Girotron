#!/bin/sh
set -eu
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "=== restart_*"
grep -n -e "restart_seconds_left" -e "restart_modal_active" -e "restart_modal_open" -e "restart_failed" -e "desktop_reboot(" "$F" | head -40