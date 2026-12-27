#!/bin/sh
#
# Rebuild the 15b image with the rebuilt USB components.
#
# The RAM-root donor is produced by Build-GiroTron-RAMRoot-Image.sh, which
# recompiles usbd, usb_hid, the DDEKit USB libraries and the rest of the
# GiroTron components from the patched MINIX tree before assembling the image.
# replace_girotron_ramroot.py then swaps that RAM-root module into the 15b
# reference image, so the 15b partitions (0xDA HDC, 0xDB log) are preserved.
#
# Usage: sh _tools/Build-GiroTron-15b-With-UsbDispatch.sh [output-image]
#
set -eu

PROJECT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
OUTPUT_IMAGE=${1:-_tools/downloads/girotron-15b-usb-dispatch-trace-20261120.img}
REFERENCE_IMAGE=${2:-}

MINIX_OBJ=${MINIX_OBJ:-/root/obj.i386}
DESTDIR=${DESTDIR:-$MINIX_OBJ/destdir.i386}
export MINIX_OBJ DESTDIR
if [ -n "$REFERENCE_IMAGE" ]; then
	GIROTRON_REFERENCE_IMAGE=$REFERENCE_IMAGE
	export GIROTRON_REFERENCE_IMAGE
fi

cd "$PROJECT_DIR"

echo "Build-GiroTron-15b with USB dispatch tracing"
echo "  MINIX_SRC=${MINIX_SRC:-/root/minix-src}"
echo "  MINIX_OBJ=$MINIX_OBJ"
echo "  DESTDIR=$DESTDIR"
echo "  reference=${REFERENCE_IMAGE:-<15b default>}"
echo "  output=$OUTPUT_IMAGE"

if [ -e "$OUTPUT_IMAGE" ]; then
	echo "Refusing to overwrite existing output: $OUTPUT_IMAGE" >&2
	exit 1
fi

sh ./Build-GiroTron-15b-Final-Image.sh "$OUTPUT_IMAGE"

sha256sum "$OUTPUT_IMAGE"
