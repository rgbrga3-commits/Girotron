#!/bin/sh
# Compila o driver `ahci` da linha 15b (sem PAE) a partir da arvore do projeto.
#
# Copia `minix/drivers/storage/ahci/ahci.c` para a arvore de construcao
# (/root/minix-src) e compila com os cross tools do MINIX. O driver e construido
# com -Werror, portanto qualquer aviso falha a compilacao -- e o que se quer
# num driver de armazenamento.
#
# Saida: /root/obj.i386/destdir.i386/service/ahci
# (a imagem e montada depois por _tools/Make-AhciAmdImage.sh)
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
S=/root/minix-src
O=/root/obj.i386
T=$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)
D=$O/destdir.i386
cp "$P/minix/drivers/storage/ahci/ahci.c" "$S/minix/drivers/storage/ahci/"
cd "$S/minix/drivers/storage/ahci"
ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" "$T/bin/nbmake-i386" -B all install 2>&1 | tail -n 12
ls -l "$D/service/ahci"