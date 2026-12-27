#!/bin/sh
# Lanca o QEMU do ensaio do Eolita e DEIXA-O A CORRER (sem conduzir), para a
# sessao ser guiada por passos, com captura entre cada tecla:
#   python3 tmp-hmp.py /tmp/el-mon.sock "sendkey tab"
#   python3 tmp-scrdump.py /tmp/el-qmp.sock /tmp/step.ppm
# Perfil: HP EliteDesk 705 G1 (q35 + ati-vga + OHCI), Opteron_G5 sem AVX/FMA.
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
SECS=${2:-150}
OUT=$T/test-results
mkdir -p "$OUT"
cd "$T" || exit 1

pkill -f GiroTronEolitaLive >/dev/null 2>&1
sleep 2
rm -f /tmp/el-qmp.sock /tmp/el-mon.sock /tmp/el.ser

setsid nohup qemu-system-i386 -name GiroTronEolitaLive -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/el.ser \
  -qmp unix:/tmp/el-qmp.sock,server=on,wait=off \
  -monitor unix:/tmp/el-mon.sock,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/el.err < /dev/null &

sleep "$SECS"
python3 tmp-scrdump.py /tmp/el-qmp.sock "$OUT/el-000.ppm" >/dev/null 2>&1
python3 PpmToPng.py "$OUT/el-000.ppm" 2>&1 | tail -1
echo "pronto: QEMU a correr (sockets /tmp/el-qmp.sock e /tmp/el-mon.sock)"