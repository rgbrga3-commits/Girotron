#!/bin/sh
# Traz as fontes do carregador MINIX (sys/arch/i386/stand) para o projecto.
set -eu
PROJ=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
B=/root/minix-upstream/ext/Stichting-MINIX-Research-Foundation-minix-1ac5313
D=$B/sys/arch/i386/stand

echo "== arvore =="
find "$D" -maxdepth 2 -type d | sed -e "s#$D#stand#" | sort | head -25

echo "== banner 'boot monitor' =="
grep -rn "boot monitor" "$D" | head -5 || true

echo "== onde se imprime 'Loading' =="
grep -rn "Loading" "$D" | head -8 || true

echo "== boot.cfg / load_mods =="
grep -rln "boot.cfg" "$D" | head -8 || true
grep -rln "load_mods" "$D" | head -8 || true

echo "== copia para o projecto =="
mkdir -p "$PROJ/minix/upstream-stand"
cp -a "$D/." "$PROJ/minix/upstream-stand/"
find "$PROJ/minix/upstream-stand" -type f | wc -l
du -sh "$PROJ/minix/upstream-stand"