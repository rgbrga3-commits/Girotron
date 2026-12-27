#!/bin/sh
# Teste da opcao 7: envia "7" repetidamente enquanto o menu esta' no countdown
# (awaitkey le UMA tecla). Com -no-reboot, um reset forcado faz o QEMU sair.
set -eu
IMG=$1
rm -f /tmp/q7.ppm /tmp/q7.qlog /tmp/q7.ser
(
    echo cont
    i=0
    while [ "$i" -lt 14 ]; do
        sleep 2
        echo "sendkey 7"
        i=$((i + 1))
    done
    sleep 70
    echo "screendump /tmp/q7.ppm"
    sleep 2
    echo quit
) | qemu-system-i386 -name GiroTronQ7 -machine q35 -m 1024M -smp 4 \
    -vga none -device ati-vga -cpu Opteron_G5 \
    -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
    -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
    -display none -serial file:/tmp/q7.ser -monitor stdio \
    -no-reboot -no-shutdown >/tmp/q7.qlog 2>&1 || true
echo "qemu terminou (rc=$?)"
ls -l /tmp/q7.ppm 2>&1 || echo "SEM captura => o QEMU saiu (RESET forcado da opcao 7)"
echo "== log =="
grep -i -e reset -e reboot -e 'no bootable' -e shutdown /tmp/q7.qlog 2>/dev/null | head -6 || true
if [ -f /tmp/q7.ppm ]; then
    python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/analyze_ppm.py /tmp/q7.ppm 2>&1 | tail -3
fi