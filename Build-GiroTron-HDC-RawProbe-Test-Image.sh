#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
OUTPUT_IMG=${1:-$SCRIPT_DIR/_tools/downloads/girotron-hdc-rawprobe-test.img}

GIROTRON_RAWPROBE_TEST=1 \
	sh "$SCRIPT_DIR/Build-GiroTron-HDC-Diagnostic-Image.sh" "$OUTPUT_IMG"
