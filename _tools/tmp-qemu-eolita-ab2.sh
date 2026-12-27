#!/bin/sh
# Ensaio final 2026-12-18 (6): retratos A (repouso) e B (Eolita aberto) e um
# unico despejo no fim (o pmemsave de 1 GB e I/O no hospedeiro).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
cd "$T" || exit 1
rm -f /tmp/ram-e.bin
pkill -f GiroTronEolitaE >/dev/null 2>&1
sleep 2
rm -f /tmp/el-qmp.sock /tmp/el-mon.sock /tmp/el.ser

setsid nohup qemu-system-i386 -name GiroTronEolitaE -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/el.ser \
  -qmp unix:/tmp/el-qmp.sock,server=on,wait=off \
  -monitor unix:/tmp/el-mon.sock,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/el.err < /dev/null &

shot() {
    python3 tmp-scrdump.py /tmp/el-qmp.sock "test-results/diag-s$1.ppm" >/dev/null 2>&1
    python3 PpmToPng.py "test-results/diag-s$1.ppm" >/dev/null 2>&1
}
send() {
    python3 tmp-hmp.py /tmp/el-mon.sock "sendkey $1" >/dev/null 2>&1
}

sleep 140
echo "== A repouso $(date +%H:%M:%S) =="
shot a
send tab
sleep 4
send right
sleep 3
send right
sleep 3
send ret
echo "== B Eolita $(date +%H:%M:%S) =="
sleep 25
shot b
echo "== despejo $(date +%H:%M:%S) =="
python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram-e.bin >/dev/null 2>&1
ls -l /tmp/ram-e.bin
pkill -f GiroTronEolitaE
echo ab2-pronto
