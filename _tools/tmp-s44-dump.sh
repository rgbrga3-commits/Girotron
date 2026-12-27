#!/bin/sh
# S44N: mantem a sessao WSL viva e vai copiando o serial para o lado Windows.
# Uso: sh tmp-s44-dump.sh [segundos]
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
LIM=${1:-240}
pgrep -x qemu-system-i386 > /dev/null 2>&1 || echo "AVISO: sem QEMU"
n=0
while [ "$n" -lt "$LIM" ]; do
    sleep 10
    strings /tmp/s44.ser > "$T/tmp-s44ser.txt" 2>/dev/null
    n=$((n + 10))
done
echo "dump: fim ($LIM s)"
