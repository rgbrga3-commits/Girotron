#!/bin/sh
# Injeta o modelo do llama2 (tokenizer.bin + TinyChat15M.bin) numa particao
# FAT32 DENTRO da imagem GiroTron .img.
#
# A imagem 15b tem o MBR com: entrada 0 = ISO9660 (0x81), entrada 1 = HDC crua
# (0xDA), entrada 2 = log de arranque (0xDB). A entrada 3 esta livre. Este passo
# acrescenta uma FAT32 (96 MiB, tipo 0x0C) colada ao fim do ficheiro e escreve a
# entrada 3 do MBR a apontar para ela. O servico girotron_llm procura primeiro
# /usr/bin/<modelo> (RAM-root; nao existe) e depois nas FAT candidatas
# (/dev/c0d0p0..p3, ver g_fat_cands) -- passa a encontra-la aqui.
#
# NAO toca na RAM-root (RAMROOT_SIZE=320 mantem-se) nem no kernel SMP.
#
# Uso:
#   sh _tools/Make-GiroTron-Llama2ModelFat.sh [entrada.img] [saida.img]
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IN=${1:-$T/downloads/girotron-15b-llama2-menu7.img}
OUT=${2:-$T/downloads/girotron-15b-llama2-menu7-model.img}
MODEL=$T/models/TinyChat15M.bin
TOK=$T/models/tokenizer.bin
FAT=/tmp/giro-llm-model-fat32.img
SIZE_MB=${MODEL_FAT_MB:-96}

[ -f "$IN" ]    || { echo "falta a imagem de entrada: $IN" >&2; exit 1; }
[ -f "$MODEL" ] || { echo "falta o modelo: $MODEL" >&2; exit 1; }
[ -f "$TOK" ]   || { echo "falta o tokenizer: $TOK" >&2; exit 1; }
for tool in mkfs.vfat mcopy mdir; do
    command -v "$tool" >/dev/null 2>&1 || { echo "falta a ferramenta $tool" >&2; exit 1; }
done

echo "== construir FAT32 ($SIZE_MB MiB) com o modelo =="
rm -f "$FAT" "$OUT"
dd if=/dev/zero of="$FAT" bs=1M count="$SIZE_MB" status=none
mkfs.vfat -F 32 -n GIROLLM "$FAT" >/dev/null
export MTOOLS_SKIP_CHECK=1
mcopy -i "$FAT" "$MODEL" ::TinyChat15M.bin
mcopy -i "$FAT" "$TOK"   ::tokenizer.bin
mdir -i "$FAT" ::

echo "== anexar a FAT32 ao fim da imagem e marcar o MBR =="
cp "$IN" "$OUT"
cat "$FAT" >> "$OUT"
python3 "$T/Add-GiroTron-Llama2ModelPartition.py" "$OUT" "$SIZE_MB"

echo "== imagem final =="
ls -l "$OUT"
sha256sum "$OUT"
