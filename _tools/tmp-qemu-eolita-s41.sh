#!/bin/sh
# Ensaio 2026-12-20 (S41): senha de arranque no LBA 2 do disco fixo.
# Disco 0 = imagem GiroTron; disco 1 = disco de teste com MBR (part.1 em 2048),
# registo VBE no LBA 1 (1024x768x32) e registo de senha "girotron" no LBA 2.
# Esperado: primeiro frame = ecra "GIROTRON - SENHA"; "errada"+ENTER ->
# "senha incorrecta (1)"; "girotron"+ENTER -> interface do GiroTron.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
PASS=${2:-$T/downloads/tmp-pass-test.img}
cd "$T" || exit 1
pkill -9 -x qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/s41.ser /tmp/s41.err /tmp/s41-helper.log

setsid nohup qemu-system-i386 -name GiroTronHP41 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -drive file="$PASS",format=raw,if=ide,index=1,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/s41.ser \
  -qmp tcp:127.0.0.1:5580,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/s41.err < /dev/null &

sleep 5
echo "== helper-key (estimulo USB/PS2) $(date +%H:%M:%S) =="
python3 helper-key.py --port 5580 --seconds 100 --interval 1.5 --mouse --quiet \
  > /tmp/s41-helper.log 2>&1
echo "== helper terminou $(date +%H:%M:%S) =="
sleep 45
echo "== primeiro ecra (bloqueio) $(date +%H:%M:%S) =="
python3 tmp-qmp-shot.py test-results/s41-1.ppm 5580
python3 PpmToPng.py test-results/s41-1.ppm
echo "== senha errada =="
python3 tmp-type-pass.py 5580 errada 2
sleep 12
python3 tmp-qmp-shot.py test-results/s41-2.ppm 5580
python3 PpmToPng.py test-results/s41-2.ppm
echo "== senha certa =="
python3 tmp-type-pass.py 5580 girotron 2
sleep 25
python3 tmp-qmp-shot.py test-results/s41-3.ppm 5580
python3 PpmToPng.py test-results/s41-3.ppm
python3 tmp-qmp-shot.py test-results/s41-4.ppm 5580
python3 PpmToPng.py test-results/s41-4.ppm
echo s41-pronto