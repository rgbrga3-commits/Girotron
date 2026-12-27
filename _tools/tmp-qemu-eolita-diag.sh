#!/bin/sh
# Ensaio 2026-12-18 (2): abrir o Eolita no QEMU perfil HP e medir o ciclo do
# desktop (vigia) antes/depois, com despejo de RAM para as linhas "vigia:".
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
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

shot() {
    python3 tmp-scrdump.py /tmp/el-qmp.sock "test-results/diag-n$1.ppm" >/dev/null 2>&1
    python3 PpmToPng.py "test-results/diag-n$1.ppm" >/dev/null 2>&1
}
send() {
    python3 tmp-hmp.py /tmp/el-mon.sock "sendkey $1" >/dev/null 2>&1
}

i=0
while [ "$i" -lt 11 ]; do
    i=$((i + 1))
    echo "arranque $i $(date +%H:%M:%S)"
    sleep 10
done
echo "== t1: interface antes do Eolita $(date +%H:%M:%S) =="
shot 1
echo "== dock -> Eolita =="
send tab
sleep 4
send right
sleep 3
send right
sleep 3
shot 2
send ret
echo "== Eolita aberto $(date +%H:%M:%S) =="
sleep 10
shot 3
sleep 15
shot 4
echo "== despejo da RAM $(date +%H:%M:%S) =="
python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram.bin
ls -l /tmp/ram.bin
pkill -f GiroTronEolitaLive
echo diag-eolita-pronto
