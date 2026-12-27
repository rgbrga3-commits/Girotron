#!/bin/sh
# S44N: arranca o QEMU do ensaio e mantem a sessao WSL viva enquanto copia o
# serial para o lado Windows (para poder ser lido com read_files).
# S44P: copia tambem a consola de debug (porta 0xE9 -> /tmp/s44.dbg), o unico
# canal que sobrevive a um pendura do sistema.
# Uso: sh tmp-s44-watch.sh [segundos]
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
LIM=${1:-240}
sh "$T/tmp-qemu-s44.sh"
n=0
while [ "$n" -lt "$LIM" ]; do
    sleep 10
    strings /tmp/s44.ser > "$T/tmp-s44ser.txt" 2>/dev/null
    cp /tmp/s44.dbg "$T/tmp-s44dbg.txt" 2>/dev/null
    n=$((n + 10))
done
echo "watch: fim ($LIM s)"
