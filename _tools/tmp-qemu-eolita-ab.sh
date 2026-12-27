#!/bin/sh
# Ensaio A/B 2026-12-18 (3): vigia do desktop ANTES e DEPOIS de abrir o Eolita.
#   /tmp/ram-a.bin = repouso (sem teclas)   /tmp/ram-b.bin = com o Eolita aberto
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
cd "$T" || exit 1
rm -f /tmp/ram-a.bin /tmp/ram-b.bin
pkill -f GiroTronEolitaAB >/dev/null 2>&1
sleep 2
rm -f /tmp/el-qmp.sock /tmp/el-mon.sock /tmp/el.ser

setsid nohup qemu-system-i386 -name GiroTronEolitaAB -machine q35 -m 1024M -smp 4 \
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
    python3 tmp-scrdump.py /tmp/el-qmp.sock "test-results/diag-p$1.ppm" >/dev/null 2>&1
    python3 PpmToPng.py "test-results/diag-p$1.ppm" >/dev/null 2>&1
}
send() {
    python3 tmp-hmp.py /tmp/el-mon.sock "sendkey $1" >/dev/null 2>&1
}

i=0
while [ "$i" -lt 17 ]; do
    i=$((i + 1))
    echo "arranque $i $(date +%H:%M:%S)"
    sleep 10
done
echo "== A) repouso $(date +%H:%M:%S) =="
shot a
python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram-a.bin >/dev/null 2>&1
ls -l /tmp/ram-a.bin
echo "== dock -> Eolita $(date +%H:%M:%S) =="
send tab
sleep 4
send right
sleep 3
send right
sleep 3
send ret
sleep 12
shot b
sleep 12
echo "== B) com o Eolita aberto $(date +%H:%M:%S) =="
python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram-b.bin >/dev/null 2>&1
ls -l /tmp/ram-b.bin
pkill -f GiroTronEolitaAB
echo ab-pronto
