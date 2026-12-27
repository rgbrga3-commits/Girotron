#!/bin/sh
# Sonda de escrita NTFS: forca os cenarios dificeis e mostra, para cada um, o
# runlist que ficou gravado e o que o ntfs-3g diz dele. Serve para investigar o
# que ainda recusamos (multi-corrida, indice com varias folhas).
#
#   sh _tools/Probe-Girotron-Ntfs-Escrita.sh [cenario...]
#
# Sem argumentos corre todos. As imagens ficam em /tmp/girotron-probe.

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK=/tmp/girotron-probe
NTFSCAT=${NTFSCAT:-/usr/bin/ntfscat}
NTFSCP=${NTFSCP:-/sbin/ntfscp}
NTFSINFO=${NTFSINFO:-/usr/bin/ntfsinfo}

mkdir -p "$WORK"
cd "$WORK" || exit 1

echo "== compilar a sonda (avisos contam como erros) =="
echo "   flags extra: ${PROBE_CFLAGS:-nenhumas}"
cc -std=gnu99 -Wall -Wextra -Werror -O1 ${PROBE_CFLAGS:-} -I"$SRC" \
    -o ntfs_write_probe "$ROOT/_tools/tests/ntfs_write_probe.c" \
    "$SRC/girotron_ntfs.c" || exit 1

run()
{
    cenario=$1
    imagem="$WORK/probe-$cenario.img"

    echo
    echo "===== cenario: $cenario ====="
    rm -f "$imagem"
    dd if=/dev/zero of="$imagem" bs=1048576 count=16 status=none
    mkntfs -F -q -L GIROTRON -c 4096 "$imagem" >/dev/null 2>&1
    ./ntfs_write_probe "$imagem" "$cenario"
    echo "-- ntfsfix -n (o ntfs-3g aceita o volume?) --"
    ntfsfix -n "$imagem" 2>&1 | tail -3
    echo "-- ntfsls -l --"
    ntfsls -f -l "$imagem" 2>&1 | head -8
    echo "-- runlists gravados (leitura independente) --"
    registo=15
    while [ "$registo" -le 24 ]; do
        if python3 "$ROOT/_tools/tests/dump_runs.py" "$imagem" "$registo" \
                2>/dev/null | grep -q "atributo 0x80"; then
            echo "  registo $registo:"
            python3 "$ROOT/_tools/tests/dump_runs.py" "$imagem" "$registo" |
                sed -n '/0x80/,$p' | sed 's/^/    /'
        fi
        registo=$((registo + 1))
    done
    echo "-- ntfscat do primeiro ficheiro de dados --"
    for nome in grande.bin lote.bin ciclo.bin; do
        if ntfsls -f "$imagem" 2>/dev/null | grep -q "^$nome$"; then
            tamanho=$("$NTFSCAT" -f "$imagem" "/$nome" 2>/dev/null | wc -c)
            echo "  $nome: $tamanho bytes lidos pelo ntfscat"
        fi
    done
    case "$cenario" in
        mkdir)
            echo "-- pasta criada por nos, vista pelo ntfs-3g --"
            ntfsls -f -l -p "/Nova Pasta" "$imagem" 2>&1 | sed 's/^/  /'
            echo -n "  ntfscat de /Nova Pasta/dentro.txt: "
            ntfscat -f "$imagem" "/Nova Pasta/dentro.txt" 2>&1 | wc -c
            echo "-- ntfs-3g a escrever dentro da pasta que criamos --"
            printf 'escrito pelo ntfscp\n' > "$WORK/do-ntfscp.txt"
            if "$NTFSCP" -f "$imagem" "$WORK/do-ntfscp.txt" \
                    "/Nova Pasta/do-ntfscp.txt" 2>&1; then
                echo "  ntfscp escreveu /Nova Pasta/do-ntfscp.txt"
                ntfsls -f -l -p "/Nova Pasta" "$imagem" 2>&1 | sed 's/^/  /'
            else
                echo "  ntfscp FALHOU dentro da nossa pasta"
            fi
            ;;
    esac
}

if [ $# -eq 0 ]; then
    set -- runs manyruns bigdir reserve
fi
for cenario in "$@"; do
    run "$cenario"
done
echo
echo "SONDA_ESCRITA_FIM"
