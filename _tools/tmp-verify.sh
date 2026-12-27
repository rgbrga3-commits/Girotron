#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
F=minix/commands/girotron/girotron_desktop.c
echo "=== retry/flag"
grep -n -E "EOLITE_DIAG_RETRY |EOLITE_DIAG_RETRIES |eolite_diag_scan_usb" "$F"
echo "=== child guard"
grep -n -B1 -A2 "if (eolite_diag_scan_usb)" "$F"
echo "=== F5"
grep -n -A4 "case INPUT_KEY_F5:" "$F"
echo "=== poll reset"
grep -n -B4 -A1 "proximas tentativas automaticas" "$F"
echo "=== rc.local"
grep -n -A4 'hdc_device = "auto-usb0"' minix/releasetools/girotron-15b-rc.local