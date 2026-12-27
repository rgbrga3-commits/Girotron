#!/bin/sh
# Ensaio 2026-12-19 (S20b): teclas por QMP input-send-event (o HMP sendkey nao
# chegou ao dock no ensaio s20). Perfil HP; duas provas: dock e Eolita aberto.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
cd "$T" || exit 1
pkill -f GiroTronEolitaS20b >/dev/null 2>&1
sleep 2
rm -f /tmp/el-mon.sock /tmp/el.ser

setsid nohup qemu-system-i386 -name GiroTronEolitaS20b -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/el.ser \
  -qmp tcp:127.0.0.1:5556,server=on,wait=off \
  -monitor unix:/tmp/el-mon.sock,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/el.err < /dev/null &

sleep 150
echo "== interface pronta $(date +%H:%M:%S) =="
STEP_SLEEP=2.0 python3 tmp-qmp-keys.py 5556 test-results/s20k tab,right,right,ret >/dev/null 2>&1
sleep 30
python3 tmp-scrdump-unix.py /tmp/el-mon.sock test-results/s20-3.ppm >/dev/null 2>&1 || \
    python3 tmp-scrdump.py tcp:127.0.0.1:5556 test-results/s20-3.ppm >/dev/null 2>&1
python3 PpmToPng.py test-results/s20-3.ppm >/dev/null 2>&1
ls -l test-results/s20k-*.ppm 2>/dev/null | tail -4
pkill -f GiroTronEolitaS20b
echo s20b-pronto