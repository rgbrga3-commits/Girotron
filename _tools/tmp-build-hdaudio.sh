#!/bin/sh
# Reconstroi o driver hdaudio a partir da fonte do projeto, com os headers da
# arvore do kernel (ABI non-PAE, regra do .clinerules) e instala no destdir.
set -eu
S=/root/minix-src
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
O=/root/obj.i386
T="$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)"
D="$O/destdir.i386"
NB=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-nbmake-i386-nonpae.sh

echo "== fonte =="
ls -l "$S/minix/drivers/audio/hdaudio/hdaudio.c" 2>&1 | head -2
# A fonte e o Makefile vem SEMPRE do projeto (o binario do destdir tem de sair
# do que esta' no repositorio, nao do que ficou na arvore de construcao).
cp /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/audio/hdaudio/hdaudio.c \
   "$S/minix/drivers/audio/hdaudio/hdaudio.c"
cp /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/audio/hdaudio/hdaudio.h \
   "$S/minix/drivers/audio/hdaudio/hdaudio.h"
# O Makefile tambem vem do projeto: e' ele que le o HDAUDIO_ABI_INC (sem esta
# copia a arvore de construcao fica com o Makefile antigo e a flag e' ignorada).
cp /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/audio/hdaudio/Makefile \
   "$S/minix/drivers/audio/hdaudio/Makefile"
cd "$S/minix/drivers/audio/hdaudio"
echo "== build (non-PAE ABI) =="
# O nbmake deste ambiente nao tem flag de "reconstruir sempre" (o -B e' modo
# de compatibilidade do make da BSD, nao o -B do GNU): apaga-se o objecto para
# garantir que a alteracao de flags (HDAUDIO_ABI_INC) chega ao compilador.
rm -f hdaudio.o hdaudio
# HDAUDIO_ABI_INC (nome que o Makefile le): os headers da ARVORE QUE PRODUZIU
# O KERNEL (/root/minix-nonpae-fix-ps2, a do tmp-nbmake-i386-nonpae.sh). O
# sysroot do destdir tem minix/type.h com phys_bytes = uint64_t (ABI PAE): o
# driver compilado contra ele passava a struct minix_mem_range com 16 bytes a
# um kernel que le 8, e o SYS_PRIV_ADD_MEM ficava com um range invalido
# (medido no QEMU: ADD_MEM=0, query=-1, vm_map_phys=MAP_FAILED).
ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" \
    HDAUDIO_ABI_INC=/root/minix-nonpae-fix-ps2/minix/include \
    sh "$NB" -B all install 2>&1 | tail -n 25
echo "== resultado =="
ls -l "$D/service/hdaudio" 2>&1
sha256sum "$D/service/hdaudio" 2>/dev/null