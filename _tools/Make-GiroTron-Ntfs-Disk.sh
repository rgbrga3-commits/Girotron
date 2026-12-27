#!/bin/sh
# Cria um disco de teste com uma particao NTFS (para o ensaio da Eolita).
#
# O disco tem um MBR com uma unica particao tipo 0x07 em LBA 2048 (1 MiB, o
# alinhamento habitual) e a particao leva um volume NTFS com os ficheiros que o
# _tools/Test-Girotron-Ntfs.sh ja sabe validar. Serve para dois ensaios:
#   * o teste de hospedeiro ler a *particao* (como a Eolita faz: abre o
#     dispositivo /dev/c0d1p0 e le a partir do inicio do fd);
#   * o QEMU arrancar com o disco como segundo disco e a Eolita mostrar
#     "HD c0d1p0" no Goto, com o volume em "NTFS (somente leitura)".
#
# Uso:
#   sh _tools/Make-GiroTron-Ntfs-Disk.sh [saida.img]

set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK="${TMPDIR:-/tmp}/girotron-ntfs-disk"
OUTPUT=${1:-"$ROOT/_tools/test-results/girotron-ntfs-disk.img"}
START_LBA=2048
PART_MB=24
DISK_MB=32
NTFSCP=${NTFSCP:-/sbin/ntfscp}

for tool in dd mkntfs "$NTFSCP" python3; do
    if ! command -v "$tool" >/dev/null 2>&1 && [ ! -x "$tool" ]; then
        echo "Ferramenta necessaria nao encontrada: $tool" >&2
        exit 1
    fi
done

rm -rf "$WORK"
mkdir -p "$WORK"
cd "$WORK"

printf 'Ola do volume NTFS da particao\n' > fonte.txt
head -c 65536 /dev/urandom > dados.bin

echo "== volume NTFS (${PART_MB} MB) =="
dd if=/dev/zero of=particao.img bs=1048576 count="$PART_MB" status=none
mkntfs -F -q -L NTFSGIRO particao.img >/dev/null
"$NTFSCP" -f particao.img fonte.txt /leia-me.txt
"$NTFSCP" -f particao.img dados.bin "/Dados da particao.bin"
"$NTFSCP" -f particao.img fonte.txt "/Copia Acentuada.txt"

echo "== disco com MBR (${DISK_MB} MB) =="
dd if=/dev/zero of=disco.img bs=1048576 count="$DISK_MB" status=none
part_sectors=$((PART_MB * 2048))
python3 "$ROOT/_tools/tests/make_mbr_partition.py" disco.img "$START_LBA" \
    "$part_sectors" 0x07
dd if=particao.img of=disco.img bs=512 seek="$START_LBA" conv=notrunc \
    status=none

echo "== verificacao da particao com a biblioteca =="
dd if=disco.img of=particao-extraida.img bs=512 skip="$START_LBA" \
    count="$part_sectors" status=none
cc -std=gnu99 -Wall -Wextra -Werror -O1 \
    -I"$ROOT/minix/commands/girotron" \
    -o ntfs_test "$ROOT/_tools/tests/girotron_ntfs_host_test.c" \
    "$ROOT/minix/commands/girotron/girotron_ntfs.c"
./ntfs_test particao-extraida.img "$WORK" 0 | tail -4

mkdir -p "$(dirname "$OUTPUT")"
cp disco.img "$OUTPUT"
echo
echo "Disco NTFS de teste: $OUTPUT"
echo "QEMU: --data-image $OUTPUT  (aparece como /dev/c0d1p0 na Eolita)"
echo "NTFS_DISK_OK"