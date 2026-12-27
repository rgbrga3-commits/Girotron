#!/bin/sh
# tmp-build-minixai.sh -- compila minixai + ai_netd com o toolchain do MINIX.
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
S=${MINIX_SRC:-/root/minix-src}
O=${MINIX_OBJ:-/root/obj.i386}
T=$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)
D=${DESTDIR:-$O/destdir.i386}
N=$T/bin/nbmake-i386

mkdir -p "$S/minix/include/minix" "$S/minix/lib/libminixai" \
	"$S/minix/servers/minixai" "$S/minix/usr.bin/minixai"

cp "$P/minix/include/minix/minixai.h" "$S/minix/include/minix/"
for f in Makefile.inc mamba.h kernels.inc kernels_impl.h \
	kernels_scalar.c kernels_avx.c dispatch.c model.c; do
	cp "$P/minix/lib/libminixai/$f" "$S/minix/lib/libminixai/"
done
cp "$P/minix/servers/minixai/Makefile" "$P/minix/servers/minixai/main.c" \
	"$S/minix/servers/minixai/"
cp "$P/minix/usr.bin/minixai/Makefile" "$P/minix/usr.bin/minixai/minixai.c" \
	"$P/minix/usr.bin/minixai/minixai_exit.c" \
	"$S/minix/usr.bin/minixai/"

echo "=== build usr.bin/minixai ==="
(cd "$S/minix/usr.bin/minixai" &&
	ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" \
	"$N" -B all install) 2>&1 | tail -n 25

echo "=== build servers/minixai ==="
(cd "$S/minix/servers/minixai" &&
	ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" \
	"$N" -B all install) 2>&1 | tail -n 25

echo "=== resultados ==="
ls -l "$D/usr/bin/minixai" "$D/service/ai_netd" 2>&1
file "$D/usr/bin/minixai" "$D/service/ai_netd" 2>&1 | sed 's/^/  /'