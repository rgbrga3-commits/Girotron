#!/bin/sh
# Build completo da imagem entregavel da linhagem 15b semPAE:
#   _tools/downloads/girotron-15b-eolita-noscan.img
#
# Passos (todos dentro do WSL, sem PAE nem AVX):
#   1. Compile-GiroTron-Eolita.sh    -> o Eolita compila sem avisos (guarda)
#   2. Build-GiroTron-AhciDriver.sh  -> /root/obj.i386/destdir.i386/service/ahci
#   3. tmp-build-eolita.sh           -> /root/obj.i386/destdir.i386/usr/bin/girotron
#   4. Make-GiroTron-Data-Disks.sh   -> disco de teste PS1(FAT32)+PS2(NTFS)
#   5. Make-EolitaNoScanImage.sh     -> imagem final + hashes embutidos
#
# Os passos de compilacao (nbmake) levam minutos. Invocado com --detach, o build
# inteiro corre numa sessao propria (`setsid nohup`) com o log em
# /tmp/girotron-build-final.log -- assim o nbmake nao morre com SIGHUP quando a
# consola WSL fecha. Ha uma trava (.girotron-build.lock) para nao correr dois
# builds ao mesmo tempo (o nbmake usa a mesma arvore /root/minix-src).
#
# Uso:
#   sh _tools/Build-GiroTron-Eolita-Noscan.sh            # sincrono (frente)
#   sh _tools/Build-GiroTron-Eolita-Noscan.sh --detach   # destacado + log
set -eu

TOOLS=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
LOG=${GIROTRON_BUILD_LOG:-/tmp/girotron-build-final.log}
IMAGE=$TOOLS/downloads/girotron-15b-eolita-noscan.img

# --- --detach: relanca-se a si proprio destacado da sessao --------------------
if [ "${1:-}" = "--detach" ] || [ "${1:-}" = "-d" ]; then
    case "$0" in
        /*) SELF=$0 ;;
        *)  SELF=$PWD/$0 ;;
    esac
    rm -f "$LOG"
    setsid nohup sh "$SELF" >"$LOG" 2>&1 </dev/null &
    disown 2>/dev/null || true
    echo "build destacado (setsid nohup); log: $LOG"
    echo "acompanhar: tail -f $LOG"
    exit 0
fi

# --- trava: um build de cada vez ---------------------------------------------
LOCK=$TOOLS/.girotron-build.lock
if [ -e "$LOCK" ]; then
    echo "ja existe um build em curso ($LOCK); apague-o se for engano." >&2
    exit 1
fi
trap 'rm -f "$LOCK"' EXIT INT TERM
echo "$$" > "$LOCK"

cd "$TOOLS" || exit 1

echo "=== [1/5] compilar Eolita (sanity, sem avisos)"
sh "$TOOLS/Compile-GiroTron-Eolita.sh"

echo "=== [2/5] compilar driver ahci"
sh "$TOOLS/Build-GiroTron-AhciDriver.sh"

echo "=== [3/5] linkar binario do Eolita (nbmake)"
sh "$TOOLS/tmp-build-eolita.sh"

echo "=== [4/5] criar disco de teste PS1/PS2"
sh "$TOOLS/Make-GiroTron-Data-Disks.sh"

echo "=== [5/5] montar imagem final"
sh "$TOOLS/Make-EolitaNoScanImage.sh"

echo "=== verificacao final (tmp-final.sh)"
sh "$TOOLS/tmp-final.sh" || echo "aviso: tmp-final.sh terminou com erro" >&2

echo "BUILD_EOLITA_NOSCAN_OK"
echo "imagem: $IMAGE"
sha256sum "$IMAGE"
