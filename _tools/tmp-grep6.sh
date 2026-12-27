#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
F=minix/commands/girotron/girotron_desktop.c
echo "=== defs"
grep -n -E "static .*som_volume_sync|static .*som_status_load|static .*refresh_storage_diagnostics|static .*refresh_product_status|static .*poll_usb_detection|static .*player_poll" "$F"
echo "=== aberturas de dispositivo no desktop (open/access a /dev)"
grep -n -E "open\(\"/dev|access\(\"/dev|fopen\(\"/dev|open\(.*DEV|mixer|audio" "$F" | grep -n -E "open|access|fopen" | head -40