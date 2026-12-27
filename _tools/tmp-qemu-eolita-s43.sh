#!/bin/sh
# Ensaio 2026-12-21 (S43): rede a pedido (`inet`) com placa emulada.
# Perfil do alvo: q35, Opteron_G5 sem AVX/FMA, ati-vga (Radeon R7), OHCI+usb.
# NIC: user-mode networking (10.0.2.15/24, gw 10.0.2.2, dns 10.0.2.3).
#   $1 = imagem   $2 = nic (e1000 | rtl8139 | virtio)
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
NIC=${2:-e1000}
cd "$T" || exit 1
pkill -9 -f "qemu-system-i3[8]6" >/dev/null 2>&1
sleep 2
rm -f /tmp/s43.ser /tmp/s43.err

case "$NIC" in
e1000)    NICDEV="-device e1000,netdev=n0,mac=52:54:00:12:34:56" ;;
rtl8139)  NICDEV="-device rtl8139,netdev=n0,mac=52:54:00:12:34:56" ;;
virtio)   NICDEV="-device virtio-net-pci,netdev=n0,mac=52:54:00:12:34:56" ;;
*) echo "nic invalida: $NIC" >&2; exit 1 ;;
esac

setsid nohup qemu-system-i386 -name GiroTronHP43 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -netdev user,id=n0 \
  $NICDEV \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/s43.ser \
  -qmp tcp:127.0.0.1:5582,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/s43.err < /dev/null &

echo "qemu a arrancar (nic=$NIC), espera 150 s ..."
sleep 150
python3 tmp-qmp-shot.py test-results/s43-1.ppm 5582
python3 PpmToPng.py test-results/s43-1.ppm
echo s43-pronto