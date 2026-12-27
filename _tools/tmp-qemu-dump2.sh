#!/bin/sh
# Arranca o QEMU do perfil HP (q35 + ati-vga + OHCI, Opteron_G5 sem AVX/FMA),
# espera em ticks visiveis, tira retrato e despeja a RAM para /tmp/ram.bin.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=$T/downloads/girotron-15b-llama2-final-menu7-model.img
cd "$T" || exit 1
rm -f /tmp/ram.bin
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
i=0
while [ "$i" -lt 12 ]; do
    i=$((i + 1))
    echo "tick $i $(date +%H:%M:%S)"
    sleep 10
done
echo "== retrato =="
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/diag-k1.ppm
python3 PpmToPng.py test-results/diag-k1.ppm
echo "== despejo =="
python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram.bin
ls -l /tmp/ram.bin
pkill -f GiroTronEolitaLive
echo dump-pronto
