#!/bin/sh
# Valida o mecanismo de teclas: envia <tecla> na janela do menu e captura.
set -eu
IMG=$1
KEY=$2
OUT=$3
rm -f "/tmp/$OUT.ppm"
(
    echo cont
    sleep 1.5
    i=0
    while [ "$i" -lt 12 ]; do
        echo "sendkey $KEY"
        sleep 0.25
        i=$((i + 1))
    done
    sleep 12
    echo "screendump /tmp/$OUT.ppm"
    sleep 2
    echo quit
) | qemu-system-i386 -name GiroTronSel -machine q35 -m 1024M -smp 4 \
    -vga std -cpu Opteron_G5 \
    -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
    -boot order=c,menu=off -accel tcg \
    -display none -monitor stdio -no-reboot -no-shutdown >"/tmp/$OUT.qlog" 2>&1 || true
if [ -f "/tmp/$OUT.ppm" ]; then
    python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/ppm2png.py \
        "/tmp/$OUT.ppm" \
        "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/$OUT.png" \
        >/dev/null 2>&1 || true
    echo "captura: /tmp/$OUT.ppm"
else
    echo "SEM captura => RESET (QEMU saiu)"
fi