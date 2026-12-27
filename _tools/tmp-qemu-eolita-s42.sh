#!/bin/sh
# Ensaio 2026-12-21 (S42): senha de arranque NO MONITOR, antes do menu 1..7.
# Disco 0 = imagem GiroTron (menu 7); disco 1 = disco de teste com MBR
# (part.1 em 2048), registo VBE no LBA 1 (1024x768x32) e registo de senha
# "girotron" no LBA 2.
# Esperado: o monitor le' APENAS o LBA 2 (int 13h) e pede "Senha:" antes do
# menu; "errada"+ENTER -> "senha incorrecta (1/3)" e novo "Senha:"; depois
# "girotron"+ENTER -> "senha aceite" -> menu 1..7 -> RETURN -> interface do
# GiroTron (sem ecra de bloqueio no desktop).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
PASS=${2:-$T/downloads/tmp-pass-test.img}
cd "$T" || exit 1
pkill -9 -f qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/s42.ser /tmp/s42.err

setsid nohup qemu-system-i386 -name GiroTronHP42 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -drive file="$PASS",format=raw,if=ide,index=1,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/s42.ser \
  -qmp tcp:127.0.0.1:5581,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/s42.err < /dev/null &

sleep 20
echo "== primero ecra (pedido de senha no monitor) $(date +%H:%M:%S) =="
python3 tmp-qmp-shot.py test-results/s42-1.ppm 5581
python3 PpmToPng.py test-results/s42-1.ppm
echo "== senha errada =="
python3 tmp-type-pass.py 5581 errada 1
sleep 4
python3 tmp-qmp-shot.py test-results/s42-2.ppm 5581
python3 PpmToPng.py test-results/s42-2.ppm
echo "== senha certa =="
python3 tmp-type-pass.py 5581 girotron 1
sleep 6
python3 tmp-qmp-shot.py test-results/s42-3.ppm 5581
python3 PpmToPng.py test-results/s42-3.ppm
echo "== RETURN no menu 1..7 =="
python3 tmp-type-pass.py 5581 "" 1
sleep 60
python3 tmp-qmp-shot.py test-results/s42-4.ppm 5581
python3 PpmToPng.py test-results/s42-4.ppm
sleep 60
python3 tmp-qmp-shot.py test-results/s42-5.ppm 5581
python3 PpmToPng.py test-results/s42-5.ppm
echo s42-pronto
