#!/bin/sh
set -eu

PROJECT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
REFERENCE_IMAGE=${GIROTRON_REFERENCE_IMAGE:-$PROJECT_DIR/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img}
BOOT_CONFIG_IMAGE=$REFERENCE_IMAGE
OUTPUT_IMAGE=${1:-$PROJECT_DIR/_tools/downloads/girotron-15b-uiW-hid-proof-smp4-sysai-derived.img}
EXPECTED_REFERENCE_SHA256=5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9
AI_KERNEL_TEST=${GIROTRON_AI_KERNEL_TEST:-1}
# GIROTRON_SMP=0 builds and replaces the kernel with a real uniprocessor
# kernel; GIROTRON_SMP=1 builds the four-CPU kernel.
SMP=${GIROTRON_SMP:-1}

if [ ! -f "$REFERENCE_IMAGE" ]; then
	echo "Canonical HID-proof base not found: $REFERENCE_IMAGE" >&2
	exit 1
fi

ACTUAL_REFERENCE_SHA256=$(sha256sum "$REFERENCE_IMAGE" | cut -d ' ' -f 1)
if [ "$ACTUAL_REFERENCE_SHA256" != "$EXPECTED_REFERENCE_SHA256" ]; then
	echo "Refusing a non-canonical reference image: $REFERENCE_IMAGE" >&2
	echo "Expected SHA-256: $EXPECTED_REFERENCE_SHA256" >&2
	echo "Actual SHA-256:   $ACTUAL_REFERENCE_SHA256" >&2
	exit 1
fi

if [ -e "$OUTPUT_IMAGE" ]; then
	echo "Refusing to overwrite existing output: $OUTPUT_IMAGE" >&2
	exit 1
fi

# Keep the canonical BOOT.CFG and all derived modules on the HID-proof lineage.
GIROTRON_AI_KERNEL_TEST="$AI_KERNEL_TEST" \
GIROTRON_BOOT_CONFIG_SOURCE="$BOOT_CONFIG_IMAGE" \
GIROTRON_KEY_SIM_MODE=1 \
GIROTRON_PRESERVE_BOOT_CONFIG=1 \
GIROTRON_REFERENCE_IMAGE="$REFERENCE_IMAGE" \
GIROTRON_SMP="$SMP" \
	sh "$PROJECT_DIR/_tools/Build-GiroTron-15b-UsbDrivers-Image.sh" \
		"$OUTPUT_IMAGE" "$REFERENCE_IMAGE"
