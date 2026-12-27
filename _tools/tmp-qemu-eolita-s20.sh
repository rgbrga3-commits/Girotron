#!/bin/sh
# Ensaio 2026-12-19 (S20): perfil HP EliteDesk 705 G1 (BIOS 2014, Radeon R7).
# Sem despejos (o pmemsave de 1 GB e' I/O no hospedeiro e estica o relogio do
# convidado): dois retratos -- ambiente de trabalho e Eolita aberto.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
cd "$T" || exit 1
pkill -f GiroTronEolitaS20 >/dev/null 2>&1
sleep 2
rm -f /tmp/el-qmp.sock /tmp/el-mon.sock /tmp/el.ser

setsid nohup qemu-system-i386 -name GiroTronEolitaS20 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/el.ser \
  -qmp unix:/tmp/el-qmp.sock,server=on,wait=off \
  -monitor unix:/tmp/el-mon.sock,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/el.err < /dev/null &

send() {
    python3 tmp-hmp.py /tmp/el-mon.sock "sendkey $1" >/dev/null 2>&1
}

sleep 150
echo "== interface pronta $(date +%H:%M:%S) =="
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/s20-1.ppm >/dev/null 2>&1
python3 PpmToPng.py test-results/s20-1.ppm >/dev/null 2>&1
send tab
sleep 4
send right
sleep 3
send right
sleep 3
send ret
sleep 35
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/s20-2.ppm >/dev/null 2>&1
python3 PpmToPng.py test-results/s20-2.ppm >/dev/null 2>&1
pkill -f GiroTronEolitaS20
echo s20-pronto