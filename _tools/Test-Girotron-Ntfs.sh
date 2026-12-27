#!/bin/sh
# Valida a biblioteca NTFS do GiroTron no host (Linux/WSL) contra volumes reais.
#
# Cria volumes NTFS com mkntfs e semeia ficheiros com ntfscp (nao e preciso
# montar: o WSL nao tem FUSE/loop), compila o teste host com -Wall -Wextra
# -Werror e verifica deteccao, geometria, $MFT, listagem da raiz e leitura de
# ficheiros. No fim cruza os resultados com as ferramentas do ntfs-3g
# (ntfsls/ntfscat) para garantir que a biblioteca concorda com uma
# implementacao independente.
#
# Nao substitui o teste em hardware: garante que o formato em disco e lido
# corretamente e que o codigo compila sem avisos antes de entrar na imagem.

set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK="${TMPDIR:-/tmp}/girotron-ntfs-tests"
NTFSCP=${NTFSCP:-/sbin/ntfscp}
NTFSLS=${NTFSLS:-/usr/bin/ntfsls}
NTFSCAT=${NTFSCAT:-/usr/bin/ntfscat}
USER_FILES=43
FILLER=40

for tool in cc dd "$NTFSCP" "$NTFSLS" "$NTFSCAT" mkntfs; do
    if ! command -v "$tool" >/dev/null 2>&1 && [ ! -x "$tool" ]; then
        echo "Ferramenta necessaria nao encontrada: $tool" >&2
        exit 1
    fi
done

rm -rf "$WORK"
mkdir -p "$WORK"
cd "$WORK"

echo "== compilar o teste host (avisos contam como erros) =="
cc -std=gnu99 -Wall -Wextra -Werror -O1 -I"$SRC" \
    -o ntfs_test "$ROOT/_tools/tests/girotron_ntfs_host_test.c" \
    "$SRC/girotron_ntfs.c"

printf 'Ola NTFS do GiroTron\n' > fonte-pequena.txt
printf 'Copia com acentos: cao, avo, cafe\n' > fonte-acentuada.txt
dd if=/dev/urandom of=fonte-grande.bin bs=1024 count=300 status=none

prepare()
{
    image=$1
    size_mb=$2
    cluster=$3

    rm -f "$image"
    dd if=/dev/zero of="$image" bs=1048576 count="$size_mb" status=none
    if [ -n "$cluster" ]; then
        mkntfs -F -q -L GIROTRON -c "$cluster" "$image" >/dev/null
    else
        mkntfs -F -q -L GIROTRON "$image" >/dev/null
    fi
    "$NTFSCP" -f "$image" fonte-pequena.txt /leia-me.txt
    "$NTFSCP" -f "$image" fonte-acentuada.txt "/Cópia Acentuada.txt"
    "$NTFSCP" -f "$image" fonte-grande.bin "/Relatorio Final 2026.bin"
    index=1
    while [ "$index" -le "$FILLER" ]; do
        # Nomes compridos de proposito: obrigam o indice da raiz a sair do
        # $INDEX_ROOT residente para registos INDX (a arvore B do NTFS).
        nome=$(printf 'relatorio-do-girotron-com-nome-comprido-%02d.txt' \
            "$index")
        "$NTFSCP" -f "$image" fonte-pequena.txt "/$nome"
        index=$((index + 1))
    done
}

run_one()
{
    image=$1
    status=0
    write_mode=$2

    echo
    echo "===== $image ====="
    if grep -aq INDX "$image"; then
        echo "-- indice nao residente (registos INDX) presente na imagem"
    else
        echo "-- nota: imagem sem INDX (raiz residente)"
    fi
    if [ "$write_mode" = "write" ]; then
        # A imagem de escrita tem 3 ficheiros (leia-me, acentuado e grande).
        ./ntfs_test "$image" "$WORK" 3 write || status=1
    else
        ./ntfs_test "$image" "$WORK" "$USER_FILES" || status=1
    fi

    echo "-- ntfsls -l (implementacao independente) --"
    "$NTFSLS" -l "$image" | sed -n '1,12p'
    if [ "$write_mode" = "write" ]; then
        echo "-- ntfsls conta os ficheiros depois da escrita --"
        "$NTFSLS" -f -l "$image" | sed -n '1,20p'
        echo "-- ntfscat confirma o que a biblioteca escreveu --"
        "$NTFSCAT" -f "$image" "/grande da biblioteca.bin" > esperado-obtido.bin \
            || status=1
        if cmp -s esperado-obtido.bin "$WORK/esperado-grande.bin"; then
            echo "ficheiro grande igual ao esperado (300+200 kB)"
        elif cmp -s esperado-obtido.bin "$WORK/esperado-grande-curto.bin"; then
            echo "ficheiro grande igual ao esperado (300 kB: crescimento recusado)"
        else
            echo "ficheiro grande DIFERENTE ($(wc -c < esperado-obtido.bin) bytes)"
            status=1
        fi
        "$NTFSCAT" -f "$image" "/substituido.txt" |
            cmp - "$WORK/esperado-substituido.txt" || status=1
        echo "conteudo da escrita confirmado pelo ntfscat"
        echo "-- ntfsfix -n (consistencia do volume escrito) --"
        ntfsfix -n "$image" 2>&1 | tail -2
        return $status
    fi
    listados=$("$NTFSLS" -l "$image" | grep -c '\.txt\|\.bin' || true)
    echo "-- ntfsls listou $listados ficheiros de utilizador (esperado $USER_FILES)"
    if [ "$listados" != "$USER_FILES" ]; then
        echo "ntfsls e o teste discordam no numero de ficheiros" >&2
        status=1
    fi

    echo "-- ntfscat compara o conteudo com o original --"
    "$NTFSCAT" "$image" /leia-me.txt | cmp - fonte-pequena.txt ||
        status=1
    "$NTFSCAT" "$image" "/Relatorio Final 2026.bin" |
        cmp - fonte-grande.bin || status=1
    echo "conteudo confirmado pelo ntfscat"
    return $status
}

failures=0
prepare ntfs-4k.img 32 "" || failures=$((failures + 1))
run_one ntfs-4k.img || failures=$((failures + 1))
prepare ntfs-512.img 32 512 || failures=$((failures + 1))
run_one ntfs-512.img || failures=$((failures + 1))

# Fase 6: a ronda de escrita precisa de um indice com uma folha so (a imagem de
# 43 ficheiros tem a arvore partida em duas folhas, e a insercao nessa arvore
# ainda exige reescrever o separador do pai: ver §6.6). Aqui usa-se um volume
# pequeno com dois ficheiros, que e o caso do dia-a-dia (pendrive recem-formatado
# ou pasta com poucos nomes).
prepare_escrita()
{
    image=$1

    rm -f "$image"
    dd if=/dev/zero of="$image" bs=1048576 count=32 status=none
    mkntfs -F -q -L GIROTRON -c 4096 "$image" >/dev/null 2>&1
    "$NTFSCP" -f "$image" fonte-pequena.txt /leia-me.txt
    "$NTFSCP" -f "$image" fonte-acentuada.txt "/Cópia Acentuada.txt"
    "$NTFSCP" -f "$image" fonte-grande.bin "/Relatorio Final 2026.bin"
}

python3 - "$WORK" <<'PY'
import pathlib
import sys

work = pathlib.Path(sys.argv[1])
big = bytes(((i * 7 + 1) & 0xff) for i in range(300 * 1024))
(work / "esperado-grande.bin").write_bytes(big + bytes([0x5A]) * (200 * 1024))
(work / "esperado-grande-curto.bin").write_bytes(big)
(work / "esperado-substituido.txt").write_bytes(
    "segunda versao, um pouco maior\n".encode())
PY
prepare_escrita ntfs-escrita.img || failures=$((failures + 1))
run_one ntfs-escrita.img write || failures=$((failures + 1))

# Volume marcado como sujo: e o que o Windows deixa quando nao fecha em
# condicoes (desligar a forca, Fast Startup, hibernacao). A escrita tem de ser
# recusada com -EROFS e com o motivo em texto, e nao com um "erro -30" seco:
# foi o sintoma do primeiro ensaio em disco real.
echo
echo "===== ntfs-sujo.img (flag dirty posto) ====="
prepare_escrita ntfs-sujo.img || failures=$((failures + 1))
python3 "$ROOT/_tools/tests/set_volume_dirty.py" ntfs-sujo.img \
    || failures=$((failures + 1))
./ntfs_test ntfs-sujo.img "$WORK" 3 dirty || failures=$((failures + 1))
python3 "$ROOT/_tools/tests/set_volume_dirty.py" ntfs-sujo.img --clear \
    >/dev/null || failures=$((failures + 1))
ntfsfix -n ntfs-sujo.img 2>&1 | tail -1



echo
if [ "$failures" -eq 0 ]; then
    echo "NTFS_TESTES_OK"
else
    echo "NTFS_TESTES_FALHARAM=$failures"
    exit 1
fi
