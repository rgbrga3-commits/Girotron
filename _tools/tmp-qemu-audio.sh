#!/bin/sh
# Diagnostico do som (HDA) no QEMU: arranca a imagem final, guarda o serial e
# capturas de ecra, e procura no serial as linhas do driver /service/hdaudio.
#
# Uso: tmp-qemu-audio.sh [img] [memMB] [segundos] [extra-qemu-args...]
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img}
MEM=${2:-1024}
SECS=${3:-150}
EXTRA=""
if [ "$#" -ge 4 ]; then
    shift 3
    EXTRA="$*"
fi
OUT=/tmp/qaudio
mkdir -p "$OUT"
rm -f "$OUT"/*.ppm "$OUT"/serial.log "$OUT"/qlog

(
  echo cont
  sleep 100
  echo "screendump $OUT/t100.ppm"
  sleep "$SECS"
  echo quit
) | qemu-system-i386 -name GiroTronAudio -machine q35 -m "${MEM}M" -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 $EXTRA \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:"$OUT"/serial.log -monitor stdio \
  -no-reboot -no-shutdown >"$OUT"/qlog 2>&1
echo "rc=$?"

echo "== tamanho do serial =="
wc -c "$OUT"/serial.log 2>/dev/null

echo "== linhas do driver de audio no serial =="
grep -n -i -e 'hdaudio' -e 'HDA' -e 'codec' -e 'audio' "$OUT"/serial.log \
    2>/dev/null | tail -40

echo "== linhas de audio no registo do qemu =="
grep -n -i -e 'hda' -e 'audio' "$OUT"/qlog 2>/dev/null | head -10
