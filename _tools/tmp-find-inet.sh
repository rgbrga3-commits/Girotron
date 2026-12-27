#!/bin/sh
set -eu
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-netinit.sh
echo "=== INET no netinit"
grep -n -e "INET" -e "inet.conf" -e "service.*inet" -e "dhcp" -e "net_status" "$F" | head -30