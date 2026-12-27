#!/bin/sh
# Ensaio no QEMU do concerto do Eolita + estados iniciais (2026-12-18).
#
# Perfil HP EliteDesk 705 G1 (q35 + ati-vga + OHCI), Opteron_G5 sem AVX/FMA.
# Passos (HMP sendkey, o caminho que chega ao pckbd):
#   1. arranque + duas capturas (relogio da barra);
#   2. TAB abre o dock em G, 6x RIGHT -> T (Terminal), ENTER, `sonda` + ENTER:
#      o excerto mostra os estados som/net/ia publicados pelo desktop;
#   3. TAB + 2x RIGHT -> E (Eolita), ENTER; captura com o rotulo "Buscar";
#   4. `g` poe o foco no campo de pesquisa (borda azul) -- captura;
#   5. escreve um caminho e ENTER; captura;
#   6. despejo de RAM para procurar o relatorio/clipboard.
#
# Uso: tmp-qemu-eolita-run.sh [imagem] [segundos-ate-a-1a-captura]
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
SECS=${2:-150}
OUT=$T/test-results
mkdir -p "$OUT"
cd "$T" || exit 1

pkill -f GiroTronEolitaRun >/dev/null 2>&1
sleep 2
rm -f /tmp/el-qmp.sock /tmp/el-mon.sock /tmp/el.ser /tmp/ram-eolita.bin \
    "$OUT"/el-*.ppm "$OUT"/el-*.png

setsid nohup qemu-system-i386 -name GiroTronEolitaRun -machine q35 -m 1024M -smp 4 \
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
    python3 tmp-scrdump.py /tmp/el-qmp.sock "$OUT/el-$1.ppm" >/dev/null 2>&1
}
send() {
    python3 tmp-hmp.py /tmp/el-mon.sock "sendkey $1" >/dev/null 2>&1
}

sleep "$SECS"
shot 000
sleep 25
shot 100
echo "== relogio da barra =="
python3 Check-GiroTron-Taskbar-Clock.py "$OUT/el-000.ppm" "$OUT/el-100.ppm" \
    2>&1 | tail -4

echo "== dock -> Terminal -> sonda =="
send tab
sleep 4
for n in 1 2 3 4 5 6; do
    send right
    sleep 3
done
shot 005
send ret
sleep 6
for k in s o n d a; do
    send "$k"
    sleep 2
done
send ret
sleep 14
shot 010

echo "== dock -> Eolita (rotulo Buscar) =="
send tab
sleep 4
for n in 1 2; do
    send right
    sleep 3
done
send ret
sleep 8
shot 020
echo "== tecla g: foco no campo de pesquisa =="
send g
sleep 4
shot 021
for k in s o n d a period m d; do
    send "$k"
    sleep 2
done
shot 022
send ret
sleep 4
shot 023

python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram-eolita.bin >/dev/null 2>&1
pkill -f GiroTronEolitaRun >/dev/null 2>&1
sleep 2

echo "== capturas =="
python3 PpmToPng.py "$OUT"/el-020.ppm "$OUT"/el-021.ppm "$OUT"/el-022.ppm \
    "$OUT"/el-023.ppm "$OUT"/el-010.ppm 2>&1 | tail -6