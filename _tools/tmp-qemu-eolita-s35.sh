#!/bin/sh
# Ensaio 2026-12-20 (S32): registo persistente do modo de video no LBA 1 do
# disco fixo. Disco 0 = imagem GiroTron (ISO, arranque); disco 1 = disco de
# teste (MBR com particao 1 em LBA 2048) com "GTVESA01 800x600x32" no LBA 1.
# O monitor le o registo dos discos 0x80..0x83 e aplica o modo -- a interface
# tem de sair a 800x600 (e nao 1024x768).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
VESA=${2:-$T/downloads/tmp-vesa-test.img}
cd "$T" || exit 1
pkill -9 -x qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/s35.ser /tmp/s35.err /tmp/s35-helper.log

setsid nohup qemu-system-i386 -name GiroTronHP32 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -drive file="$VESA",format=raw,if=ide,index=1,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/s35.ser \
  -qmp tcp:127.0.0.1:5574,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/s35.err < /dev/null &

# Mensagens do monitor (texto) antes do VBE: captura cedo.
sleep 12
python3 tmp-qmp-shot.py test-results/s35-0.ppm 5574
python3 PpmToPng.py test-results/s35-0.ppm
echo "== helper-key (estimulo USB/PS2) $(date +%H:%M:%S) =="
python3 helper-key.py --port 5574 --seconds 100 --interval 1.5 --mouse --quiet \
  > /tmp/s35-helper.log 2>&1
echo "== helper terminou $(date +%H:%M:%S) =="
sleep 45
echo "== interface pronta $(date +%H:%M:%S) =="
python3 tmp-qmp-shot.py test-results/s35-1.ppm 5574
python3 PpmToPng.py test-results/s35-1.ppm
sleep 120
python3 tmp-qmp-shot.py test-results/s35-2.ppm 5574
python3 PpmToPng.py test-results/s35-2.ppm
echo s35-pronto