#!/bin/sh
# Cria o disco com os ficheiros REAIS do llama2 numa particao FAT32 (MBR +
# particao 1 tipo 0x0C), no molde dos testes de particao FAT do projeto.
set -eu

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
MODELS=$P/_tools/models
OUT=$P/_tools/downloads/girotron-llm-model-disk.img
PS1=/tmp/giro-llm-fat32.img
SIZE_MB=96
SECTOR=512

[ -f "$MODELS/stories15M.bin" ] || { echo "falta $MODELS/stories15M.bin" >&2; exit 1; }
[ -f "$MODELS/tokenizer.bin" ]  || { echo "falta $MODELS/tokenizer.bin" >&2; exit 1; }

rm -f "$PS1" "$OUT"
dd if=/dev/zero of="$PS1" bs=1M count=$SIZE_MB status=none
mkfs.vfat -F 32 -n GIROLLM "$PS1" >/dev/null
export MTOOLS_SKIP_CHECK=1
mcopy -i "$PS1" "$MODELS/stories15M.bin" ::stories15M.bin
mcopy -i "$PS1" "$MODELS/tokenizer.bin"  ::tokenizer.bin
echo "== conteudo FAT32 =="
mdir -i "$PS1" ::

TOTAL_MB=$((SIZE_MB + 4))
dd if=/dev/zero of="$OUT" bs=1M count=$TOTAL_MB status=none
parted -s "$OUT" mklabel msdos
parted -s "$OUT" unit s mkpart primary fat32 2048 $((2048 + SIZE_MB * 2048 - 1))
parted -s "$OUT" set 1 lba on
dd if="$PS1" of="$OUT" bs=$SECTOR seek=2048 conv=notrunc status=none
sync
echo "== disco MBR ==" 
parted -s "$OUT" unit MB print
ls -l "$OUT"
sha256sum "$OUT"