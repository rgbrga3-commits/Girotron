#!/bin/sh
# Imagem de ENSAIO do driver de audio: parte da imagem final e troca SO' o
# /service/hdaudio pelo binario acabado de compilar no destdir. Serve para
# iterar no driver (o tmp-make-deliverable.sh refaz tudo e leva minutos).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
SRC=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
OUT=${2:-/tmp/test-hdaudio.img}
HDA=/root/obj.i386/destdir.i386/service/hdaudio

cd "$T" || exit 1
echo "== extrair a RAM-root de $SRC =="
rm -f /tmp/tr-root.mfs /tmp/tr-root2.mfs
python3 Patch-GiroTron-MemoryModule.py --extract "$SRC" /tmp/tr-root.mfs >/dev/null

echo "== trocar service/hdaudio ($(wc -c < "$HDA") bytes) =="
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/tr-root.mfs service/hdaudio \
    "$HDA" /tmp/tr-root2.mfs

echo "== gravar a imagem de ensaio =="
rm -f "$OUT"
python3 Patch-GiroTron-MemoryModule.py --replace "$SRC" /tmp/tr-root2.mfs "$OUT"
ls -l "$OUT"