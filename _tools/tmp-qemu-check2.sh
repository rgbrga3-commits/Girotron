#!/bin/sh
# Ensaio 2026-12-18: arranca a imagem nova no perfil HP, espera 100 s, tira
# retrato, manda 3 TAB pelo HMP, retrato outra vez, despeja a RAM.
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
while [ "$i" -lt 10 ]; do
    i=$((i + 1))
    echo "tick $i $(date +%H:%M:%S)"
    sleep 10
done
echo "== retrato 1 =="
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/diag-m1.ppm
python3 PpmToPng.py test-results/diag-m1.ppm
echo "== 3 TAB =="
python3 tmp-hmp.py /tmp/el-mon.sock "sendkey tab"
sleep 2
python3 tmp-hmp.py /tmp/el-mon.sock "sendkey tab"
sleep 2
python3 tmp-hmp.py /tmp/el-mon.sock "sendkey tab"
sleep 3
echo "== retrato 2 =="
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/diag-m2.ppm
python3 PpmToPng.py test-results/diag-m2.ppm
echo "== despejo =="
python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram.bin
ls -l /tmp/ram.bin
pkill -f GiroTronEolitaLive
echo check-pronto
