#!/bin/bash
# Experimento: compilar o ahci.c PRISTINE (MINIX original) e montar imagem de teste.
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
S=/root/minix-src
O=/root/obj.i386
T=$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)
D=$O/destdir.i386
echo "=== guardar versao atual do projeto"
sha256sum "$P/minix/drivers/storage/ahci/ahci.c" /root/minix-pristine/minix/drivers/storage/ahci/ahci.c
cp "$P/minix/drivers/storage/ahci/ahci.c" "$P/minix/drivers/storage/ahci/ahci.c.girotron-bak"
echo "=== instalar pristine na arvore de build"
cp /root/minix-pristine/minix/drivers/storage/ahci/ahci.c "$S/minix/drivers/storage/ahci/"
cp /root/minix-pristine/minix/drivers/storage/ahci/ahci.h "$S/minix/drivers/storage/ahci/" 2>/dev/null || true
cd "$S/minix/drivers/storage/ahci" || exit 1
ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" "$T/bin/nbmake-i386" -B all install 2>&1 | tail -n 8
echo "BUILD_RC=${PIPESTATUS[0]}"
ls -l "$D/service/ahci"
sha256sum "$D/service/ahci"
echo "=== montar imagem de teste (base ahci-amd intocada)"
cd "$P/_tools" || exit 1
sh Make-EolitaNoScanImage.sh downloads/girotron-15b-ahci-amd.img downloads/girotron-15b-ahci-pristine-test.img
echo "MAKE_RC=$?"
echo "=== restaurar projeto (ficheiro do projeto fica como estava)"
mv "$P/minix/drivers/storage/ahci/ahci.c.girotron-bak" "$P/minix/drivers/storage/ahci/ahci.c"
sha256sum "$P/minix/drivers/storage/ahci/ahci.c"
