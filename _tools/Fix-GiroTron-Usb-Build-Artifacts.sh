#!/bin/sh
#
# Repara artefactos de build truncados (por exemplo pela falha de energia de
# 22/11/2026, que deixou um usbd.o com 0 bytes): o bmake nao os recompila (o
# "-B" do bmake e o modo de compatibilidade, nao "sempre refazer"), pelo que
# uma imagem de produto pode sair com um usbd invalido - o servico morre sem
# escrever um unico traco e o HDC fica sem dispositivo ("IPC HDC").
#
# A ordem importa: as bibliotecas libddekit primeiro, porque o usbd, o
# usb_storage e o usb_hid ligam contra elas.
#
# Uso: sh _tools/Fix-GiroTron-Usb-Build-Artifacts.sh
#
set -u
MINIX_SRC=${MINIX_SRC:-/root/minix-src/minix}
MINIX_OBJ=${MINIX_OBJ:-/root/obj.i386}
DESTDIR=${DESTDIR:-$MINIX_OBJ/destdir.i386}
TOOLDIR=${TOOLDIR:-$(ls -d "$MINIX_OBJ"/tooldir.* 2>/dev/null | head -1)}
NBMAKE_I386=${NBMAKE_I386:-$TOOLDIR/bin/nbmake-i386}

if [ ! -x "$NBMAKE_I386" ]; then
	echo "MINIX i386 build tools not found under $TOOLDIR" >&2
	exit 1
fi

echo "Discarding zero-byte objects and driver binaries"
find "$MINIX_SRC/drivers/usb" "$MINIX_SRC/lib/libddekit" \
	\( -name '*.o' -o -name '*.a' \) -size 0c -delete 2>/dev/null || true
find "$MINIX_SRC/drivers/usb" -size 0c \
	\( -name usbd -o -name usb_storage -o -name usb_hid \) -delete 2>/dev/null || true

# Reinstalar sempre: o install com -h sha256 salta a copia quando o hash bate
# certo com o METALOG, e um ficheiro corrompido com o mesmo tamanho podia
# sobreviver.
rm -f "$DESTDIR/service/usbd" "$DESTDIR/service/usb_storage" \
	"$DESTDIR/service/usb_hid" \
	"$DESTDIR/usr/lib/libddekit.a" \
	"$DESTDIR/usr/lib/libddekit_usb_server.a" \
	"$DESTDIR/usr/lib/libddekit_usb_client.a"

for dir in \
	lib/libddekit/build/ddekit \
	lib/libddekit/build/ddekit_usb_server \
	lib/libddekit/build/ddekit_usb_client \
	drivers/usb/usbd \
	drivers/usb/usb_storage \
	drivers/usb/usb_hid
do
	echo "Rebuilding $dir"
	(
		cd "$MINIX_SRC/$dir" || exit 1
		ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
	) || exit 1
done

if find "$MINIX_SRC/drivers/usb" -name '*.o' -size 0c | grep -q .; then
	echo "Truncated USB object survived the rebuild" >&2
	exit 1
fi
for service in usbd usb_storage usb_hid; do
	if [ ! -s "$DESTDIR/service/$service" ]; then
		echo "Missing after the rebuild: $DESTDIR/service/$service" >&2
		exit 1
	fi
done
echo "USB build artifacts repaired; rebuild the image with"
echo "  sh _tools/Build-GiroTron-15b-UsbDrivers-Image.sh <saida.img>"
