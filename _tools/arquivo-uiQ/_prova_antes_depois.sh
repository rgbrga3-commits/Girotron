#!/bin/sh
# Prova "antes/depois" da recuperacao de gravacao no FAT.
#
# Compila o mesmo teste contra uma copia do girotron_fat.c com os `goto fail;`
# trocados pelo `return` antigo (sem devolver a FAT os clusters que ficaram por
# usar) e mostra o que o fsck.vfat diz do volume escrito por esse codigo.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK="${TMPDIR:-/tmp}/giro-antes"

rm -rf "$WORK"
mkdir -p "$WORK"
cd "$WORK"

cp "$SRC/girotron_fat.c" fat_antigo.c
sed -i 's|goto fail;|return written > 0 ? (int)written : result;|' fat_antigo.c
echo "== gotos que restaram no codigo antigo: $(grep -c 'goto fail' fat_antigo.c) =="

cc -std=gnu99 -O1 -I"$SRC" -o fat_antes \
    "$ROOT/_tools/tests/girotron_fat_write_consistency.c" fat_antigo.c 2>&1 | tail -5

dd if=/dev/zero of=antes.img bs=1048576 count=64 status=none
mkfs.vfat -F 32 -n GIROANTES antes.img >/dev/null

echo "=== codigo ANTIGO (sem recuperacao) ==="
./fat_antes antes.img | tail -10

echo "=== fsck do volume escrito pelo codigo ANTIGO ==="
if fsck.vfat -n antes.img; then
    echo "fsck: sem erros (o defeito nao era este?)"
else
    echo "fsck: ACUSOU erros -- o Windows pediria scandisk"
fi