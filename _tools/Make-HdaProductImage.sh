#!/bin/sh
# Monta a imagem de produto com o audio HDA integrado.
#
# Parte do ramroot da imagem de referencia (girotron-15b-kbd-mouse-fix.img),
# acrescenta o driver (/service/hdaudio + /etc/system.conf.d/hdaudio) e o
# arranque no rc.local, e reempacota o MOD06_MEMORY. O BOOT, o KERNEL e o
# BOOT.CFG ficam os da linha v69.
#
# Uso:
#   sh _tools/Make-HdaProductImage.sh [imagem-de-saida]
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
SRC=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools
BASE=$T/downloads/girotron-15b-kbd-mouse-fix-BOOTok-soOHCI-semPAE.img
PREV=$T/downloads/girotron-15b-kbd-mouse-fix.img
BIN=/root/obj.i386/destdir.i386/service/hdaudio
OUT=${1:-/tmp/girotron-15b-audio.img}

cd "$T" || exit 1

# 1) Ramroot da imagem de produto atual (mantem o §27 intacto).
python3 Extract-GiroTron-RamRoot.py "$PREV" /tmp/prod-root.mfs >/dev/null

# 2) Perfil de servico e binario do hdaudio.
#
# Reutilizam-se inodes EXISTENTES e muda-se-lhes o nome: criar inodes novas
# na RAM-root nao e visivel para o MFS em execucao (a entrada aparece mas com
# 0 bytes), enquanto que escrever em inodes ja usadas funciona.
# Os slots emprestados sao o driver de uma placa DEC 21140A (hardware que nao
# existe nestas maquinas, nem no USB nem em nenhuma NIC usada).
python3 Make-HdaServiceConf.py hdaudio /tmp/hdaudio.conf
python3 Patch-GiroTron-RamRootFile.py --rename /tmp/prod-root.mfs \
    service/dec21140A hdaudio /tmp/prod-a1.mfs
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/prod-a1.mfs \
    service/hdaudio "$BIN" /tmp/prod-a2.mfs
python3 Patch-GiroTron-RamRootFile.py --rename /tmp/prod-a2.mfs \
    etc/system.conf.d/dec21140A hdaudio /tmp/prod-a3.mfs
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/prod-a3.mfs \
    etc/system.conf.d/hdaudio /tmp/hdaudio.conf /tmp/prod-a4.mfs

# 2b) Player de audio e som de abertura.
#
# O /usr/bin/player entra por --rename de /usr/bin/bdes (cifra DES, nao usada
# do MINIX, que o GiroTron nao usa) e o WAV do som de abertura viaja no lugar
# do /service/sb16 (driver ISA que estas maquinas nao tem); o rc.local move-o
# para /desktop/sons no primeiro arranque.
python3 Patch-GiroTron-RamRootFile.py --rename /tmp/prod-a4.mfs \
    usr/bin/bdes player /tmp/prod-a5.mfs
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/prod-a5.mfs \
    usr/bin/player /root/obj.i386/destdir.i386/usr/bin/player /tmp/prod-a6.mfs
# Som de abertura: usa o WAV do projeto (_tools/sounds/girotron-startup.wav) se
# existir; sem ele, gera o acorde proprio (ver Make-GiroTron-StartupSound.py).
if [ -f "$T/sounds/girotron-startup.wav" ]; then
    python3 Make-GiroTron-StartupSound.py /tmp/girotron-startup.wav \
        "$T/sounds/girotron-startup.wav"
else
    python3 Make-GiroTron-StartupSound.py /tmp/girotron-startup.wav
fi
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/prod-a6.mfs \
    service/sb16 /tmp/girotron-startup.wav /tmp/prod-a7.mfs

# 3) Desktop com o Player e rc.local com o arranque do audio.
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/prod-a7.mfs \
    usr/bin/girotron /root/obj.i386/destdir.i386/usr/bin/girotron \
    /tmp/prod-a7b.mfs
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/prod-a7b.mfs \
    usr/etc/rc.local "$SRC/girotron-15b-rc.local" /tmp/prod-a8.mfs

# 4) Reempacotar o modulo de memoria.
python3 Patch-GiroTron-MemoryModule.py --replace "$BASE" /tmp/prod-a8.mfs \
    "$OUT"

echo "imagem de produto: $OUT"
sha256sum "$OUT"
python3 List-GiroTron-RamRoot.py /tmp/prod-a8.mfs hdaudio player sb16