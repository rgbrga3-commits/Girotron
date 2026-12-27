#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MINIX_SRC=${MINIX_SRC:-/root/minix-src}
RELEASE_FUNCTIONS=$MINIX_SRC/releasetools/release.functions
OUTPUT_IMG=${1:-$SCRIPT_DIR/_tools/downloads/girotron-hdc-ide-diagnostic.img}

if [ -e "$OUTPUT_IMG" ]; then
	echo "Refusing to overwrite existing output: $OUTPUT_IMG" >&2
	exit 1
fi
if [ ! -s "$RELEASE_FUNCTIONS" ]; then
	echo "MINIX release.functions not found: $RELEASE_FUNCTIONS" >&2
	exit 1
fi

DIAGNOSTIC_DIR=$(mktemp -d "${TMPDIR:-/tmp}/girotron-hdc-diagnostic.XXXXXX")
cleanup()
{
	rm -rf -- "$DIAGNOSTIC_DIR"
}
trap cleanup EXIT HUP INT TERM

mkdir -p "$DIAGNOSTIC_DIR/releasetools"
cp -- "$RELEASE_FUNCTIONS" "$DIAGNOSTIC_DIR/releasetools/release.functions"
python3 - "$DIAGNOSTIC_DIR/releasetools/release.functions" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
contents = path.read_text()
current = (
    "menu=Iniciar GiroTron:vesa 1024x768x32;"
    "multiboot /kernel rootdevname=imgrd console=console"
)
diagnostic = (
    "menu=HDC Diagnostic (serial):multiboot "
    "/kernel rootdevname=imgrd console=tty00"
)
if contents.count(current) != 1 or contents.count("default=1") != 1:
    raise SystemExit("Unexpected release.functions boot menu; refusing to edit")
if diagnostic in contents:
    raise SystemExit("Diagnostic boot entry already exists")

contents = contents.replace(
    current + "\n", current + "\n" + diagnostic + "\n", 1
).replace("default=1", "default=2", 1)
path.write_text(contents)
PY

GIROTRON_RC_FILE=$SCRIPT_DIR/minix/releasetools/girotron_x86.rc \
GIROTRON_RELEASETOOLSDIR=$DIAGNOSTIC_DIR/releasetools \
sh "$SCRIPT_DIR/Build-GiroTron-RAMRoot-Image.sh" "$OUTPUT_IMG"
