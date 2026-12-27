#!/bin/sh
# Ensaio no QEMU da sonda como BINARIO /usr/bin/sonda (2026-12-18).
#
# Passos (todos por HMP sendkey, que e' o caminho que chega ao pckbd):
#   1. arranque + duas capturas para o relogio da barra;
#   2. TAB abre o dock na 1a letra (G, o programa em uso); 6x RIGHT chega a T
#      (Terminal); ENTER abre a janela;
#   3. escreve `sonda` na linha do comando e ENTER;
#   4. captura a saida no console e despeja a RAM para procurar o relatorio.
#
# Uso: tmp-qemu-sonda-run.sh [imagem] [segundos-ate-a-1a-captura]
# Perfil: HP EliteDesk 705 G1 (q35 + ati-vga + OHCI), Opteron_G5 sem AVX/FMA.
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
SECS=${2:-150}
OUT=$T/test-results
mkdir -p "$OUT"
cd "$T" || exit 1

pkill -f qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/sr3-qmp.sock /tmp/sr3-mon.sock /tmp/sr3.ser /tmp/ram-sonda-ok.bin \
    "$OUT"/sr3-*.ppm "$OUT"/sr3-*.png

setsid nohup qemu-system-i386 -name GiroTronSondaRun -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/sr3.ser \
  -qmp unix:/tmp/sr3-qmp.sock,server=on,wait=off \
  -monitor unix:/tmp/sr3-mon.sock,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/sr3.err < /dev/null &

shot() {
    python3 tmp-scrdump.py /tmp/sr3-qmp.sock "$OUT/sr3-$1.ppm" >/dev/null 2>&1
}
send() {
    python3 tmp-hmp.py /tmp/sr3-mon.sock "sendkey $1" >/dev/null 2>&1
}

sleep "$SECS"
shot 000
sleep 25
shot 100
echo "== relogio da barra =="
python3 Check-GiroTron-Taskbar-Clock.py "$OUT/sr3-000.ppm" "$OUT/sr3-100.ppm" \
    2>&1 | tail -6

echo "== dock -> Terminal =="
send tab
sleep 4
for n in 1 2 3 4 5 6; do
    send right
    sleep 3
done
shot 010
send ret
sleep 6
shot 011

echo "== escrever e executar sonda =="
for k in s o n d a; do
    send "$k"
    sleep 2
done
shot 012
send ret
sleep 12
shot 013

python3 tmp-dump-ram.py /tmp/sr3-qmp.sock /tmp/ram-sonda-ok.bin >/dev/null 2>&1
pkill -f GiroTronSondaRun >/dev/null 2>&1
sleep 2

echo "== capturas =="
python3 PpmToPng.py "$OUT"/sr3-010.ppm "$OUT"/sr3-011.ppm "$OUT"/sr3-012.ppm \
    "$OUT"/sr3-013.ppm 2>&1 | tail -4
echo "== relatorio no despejo de RAM =="
python3 - <<'EOF'
import re
data = open('/tmp/ram-sonda-ok.bin', 'rb').read()
print('despejo: %d MiB' % (len(data) >> 20))
pattern = rb'SONDA GIROTRON  [A-Z][a-z]{2} [A-Z][a-z]{2} [ 0-9][0-9] [0-9:]{8} [0-9]{4}'
headers = re.findall(pattern, data)
print("cabecalhos 'SONDA GIROTRON <ctime>':", len(headers))
for hit in headers[:3]:
    print('  ', hit.decode('latin-1'))
for needle in (b'== FIM DA SONDA (so', b'GERENCIADOR DE STATUS',
               b'girotron-status.log', b'girotron-clipboard.txt',
               b'F11 no Eolita grava sonda.md'):
    print('%-34s %d' % (needle.decode('latin-1'), data.count(needle)))
EOF