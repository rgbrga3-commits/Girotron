#!/bin/sh
# Teste da opcao 7 na janela certa (o menu esta' de pe ~1-3 s; countdown 0).
# Com -no-reboot, um reset forcado faz o QEMU SAIR (sem captura).
set -eu
IMG=$1
rm -f /tmp/q7b.ppm /tmp/q7b.qlog
(
    echo cont
    sleep 1.5
    i=0
    while [ "$i" -lt 12 ]; do
        echo "sendkey 7"
        sleep 0.25
        i=$((i + 1))
    done
    sleep 10
    echo "screendump /tmp/q7b.ppm"
    sleep 2
    echo quit
) | qemu-system-i386 -name GiroTronQ7b -machine q35 -m 1024M -smp 4 \
    -vga std -cpu Opteron_G5 \
    -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
    -boot order=c,menu=off -accel tcg \
    -display none -monitor stdio -no-reboot -no-shutdown >/tmp/q7b.qlog 2>&1 || true
echo "qemu terminou"
if [ -f /tmp/q7b.ppm ]; then
    echo "captura existe => NAO houve reset (a opcao 7 nao foi aceite)"
    python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/ppm2png.py \
        /tmp/q7b.ppm \
        /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/q7b.png >/dev/null 2>&1 || true
else
    echo "SEM captura => o QEMU saiu: RESET FORCADO pela opcao 7 (confirmado)"
fi