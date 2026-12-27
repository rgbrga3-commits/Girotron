#!/bin/sh
# Varredura do menu: captura 1..8 s (o menu e' TEXTO, visivel com -vga std).
set -eu
IMG=$1
rm -f /tmp/ms?.ppm /tmp/ms.qlog
(
    echo cont
    for t in 1 2 3 4 5 6 7 8; do
        sleep 1
        echo "screendump /tmp/ms$t.ppm"
    done
    sleep 1
    echo quit
) | qemu-system-i386 -name GiroTronSweep -machine q35 -m 1024M -smp 4 \
    -vga std -cpu Opteron_G5 \
    -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
    -boot order=c,menu=off -accel tcg \
    -display none -monitor stdio -no-reboot -no-shutdown >/tmp/ms.qlog 2>&1 || true
R=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results
for t in 1 2 3 4 5 6 7 8; do
    f=/tmp/ms$t.ppm
    [ -f "$f" ] || continue
    python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/ppm2png.py "$f" "$R/ms$t.png" >/dev/null 2>&1 || true
    printf 'ms%s ' "$t"
    python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/analyze_ppm.py "$f" 2>&1 | tail -1
done