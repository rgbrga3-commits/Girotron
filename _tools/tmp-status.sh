#!/bin/bash
TAG=${1:-rt1}
S=/tmp/$TAG.serial.log
echo "=== hora $(date +%H:%M:%S)"
echo "=== qemu"
pgrep -af qemu-system-i386 | cut -c1-80
echo "=== ficheiro serie"
ls -l --time-style=+%H:%M:%S "$S" 2>/dev/null
echo "=== marcadores GiroTron"
grep -a "GiroTron:" "$S" 2>/dev/null | tail -n 25
echo "=== marcadores sonda-eolite"
grep -a "sonda-eolite" "$S" 2>/dev/null | tail -n 15
echo "=== ultimas linhas cruas"
tail -n 8 "$S" 2>/dev/null
