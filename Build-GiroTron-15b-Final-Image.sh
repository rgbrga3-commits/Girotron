#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MINIX_SRC=${MINIX_SRC:-/root/minix-src}
MINIX_OBJ=${MINIX_OBJ:-$MINIX_SRC/obj}
export MINIX_SRC MINIX_OBJ
REFERENCE_IMAGE=${GIROTRON_REFERENCE_IMAGE:-$SCRIPT_DIR/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img}
EXPECTED_REFERENCE_SHA256=5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9
OUTPUT_IMAGE=${1:-$SCRIPT_DIR/_tools/downloads/girotron-15b-usb-drivers.img}

if [ ! -f "$REFERENCE_IMAGE" ]; then
	echo "15b reference image not found: $REFERENCE_IMAGE" >&2
	exit 1
fi
ACTUAL_REFERENCE_SHA256=$(sha256sum "$REFERENCE_IMAGE" | cut -d ' ' -f 1)
if [ "$ACTUAL_REFERENCE_SHA256" != "$EXPECTED_REFERENCE_SHA256" ]; then
	echo "Refusing a non-canonical 15b reference image: $REFERENCE_IMAGE" >&2
	echo "Expected SHA-256: $EXPECTED_REFERENCE_SHA256" >&2
	echo "Actual SHA-256:   $ACTUAL_REFERENCE_SHA256" >&2
	exit 1
fi
BOOT_CONFIG_SOURCE=${GIROTRON_BOOT_CONFIG_SOURCE:-$REFERENCE_IMAGE}
if [ ! -f "$BOOT_CONFIG_SOURCE" ]; then
	echo "BOOT.CFG source image not found: $BOOT_CONFIG_SOURCE" >&2
	exit 1
fi
BOOT_CONFIG_SHA256=$(sha256sum "$BOOT_CONFIG_SOURCE" | cut -d ' ' -f 1)
if [ "$BOOT_CONFIG_SHA256" != "$EXPECTED_REFERENCE_SHA256" ]; then
	echo "Refusing BOOT.CFG from an image other than the canonical reference: $BOOT_CONFIG_SOURCE" >&2
	echo "Expected image SHA-256: $EXPECTED_REFERENCE_SHA256" >&2
	echo "Actual image SHA-256:   $BOOT_CONFIG_SHA256" >&2
	exit 1
fi
if [ "$REFERENCE_IMAGE" = "$OUTPUT_IMAGE" ]; then
	echo "Output must not overwrite the 15b reference image." >&2
	exit 1
fi
if [ -e "$OUTPUT_IMAGE" ]; then
	echo "Refusing to overwrite existing output: $OUTPUT_IMAGE" >&2
	exit 1
fi

TEMP_DIR=$(mktemp -d "$MINIX_OBJ/.girotron-15b-build.XXXXXX")
cleanup()
{
	rm -rf -- "$TEMP_DIR"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

GIROTRON_HDC_MAIN_FILE_IS_OVERRIDE=1 \
GIROTRON_DESKTOP_FILE_IS_OVERRIDE=1 \
GIROTRON_RC_FILE="$SCRIPT_DIR/minix/releasetools/girotron_x86.rc" \
GIROTRON_BOOTLOG_USB_PARTITION=${GIROTRON_BOOTLOG_USB_PARTITION:-1} \
GIROTRON_DEVMAND_DIAGNOSTICS=${GIROTRON_DEVMAND_DIAGNOSTICS:-1} \
	sh "$SCRIPT_DIR/Build-GiroTron-RAMRoot-Image.sh" \
	"$TEMP_DIR/ramroot-donor.img"

case "${GIROTRON_SMP:-0}" in
0|1) REPLACE_KERNEL=--replace-kernel ;;
*)
	echo "GIROTRON_SMP must be 0 or 1" >&2
	exit 1
	;;
esac

case "${GIROTRON_PM_EXIT_TRACE:-0}" in
0) REPLACE_PM= ;;
1) REPLACE_PM=--replace-pm ;;
*)
	echo "GIROTRON_PM_EXIT_TRACE must be 0 or 1" >&2
	exit 1
	;;
esac

REPLACE_VM=--replace-vm
REPLACE_BOOT_MONITOR=--replace-boot-monitor
PRESERVE_RAMROOT=
PRESERVE_UIW_DEFAULT=0
if [ "${GIROTRON_SMP:-0}" = 1 ] &&
   [ "${GIROTRON_PAE:-0}" = 0 ] &&
   [ "${GIROTRON_AVX:-0}" = 0 ]; then
	PRESERVE_UIW_DEFAULT=1
fi
case "${GIROTRON_PRESERVE_UIW_MODULES:-$PRESERVE_UIW_DEFAULT}" in
	0) ;;
	1)
		REPLACE_VM=
		REPLACE_BOOT_MONITOR=
		PRESERVE_RAMROOT=--preserve-ramroot
		;;
	*)
		echo "GIROTRON_PRESERVE_UIW_MODULES must be 0 or 1" >&2
		exit 1
		;;
esac

case "${GIROTRON_PRESERVE_BOOT_MONITOR:-0}" in
	0) ;;
	1) REPLACE_BOOT_MONITOR= ;;
	*)
		echo "GIROTRON_PRESERVE_BOOT_MONITOR must be 0 or 1" >&2
		exit 1
		;;
esac

# Preserva o kernel e/ou o modulo VM da imagem de referencia. O kernel/VM
# construidos a partir de uma arvore com codigo PAE ativo nao servem para a
# linhagem SMP+nao-PAE (provocam reboot antes da interface), mas a RAM-root e o
# monitor de boot continuam a ser substituidos pelos do projeto.
case "${GIROTRON_PRESERVE_KERNEL:-0}" in
	0) ;;
	1) REPLACE_KERNEL= ;;
	*)
		echo "GIROTRON_PRESERVE_KERNEL must be 0 or 1" >&2
		exit 1
		;;
esac
case "${GIROTRON_PRESERVE_VM:-0}" in
	0) ;;
	1) REPLACE_VM= ;;
	*)
		echo "GIROTRON_PRESERVE_VM must be 0 or 1" >&2
		exit 1
		;;
esac

STAGE=baseline
if [ "${GIROTRON_SMP:-0}" = 1 ]; then
	STAGE=SMP
fi
if [ "${GIROTRON_PAE:-0}" = 1 ]; then
	STAGE=PAE
fi
if [ "${GIROTRON_AVX:-0}" = 1 ]; then
	STAGE=AVX
fi

set -- $REPLACE_KERNEL $REPLACE_BOOT_MONITOR $REPLACE_VM $REPLACE_PM \
	$PRESERVE_RAMROOT --stage "$STAGE" \
	--manifest "$OUTPUT_IMAGE.modules.json" \
	--source-file HID_INTERRUPT_NAK_OHCI="$SCRIPT_DIR/minix/drivers/usb/usbd/hcd/ohci/ohci.c" \
	--source-file HID_INTERRUPT_NAK_HCD_CORE="$SCRIPT_DIR/minix/drivers/usb/usbd/hcd/hcd.c" \
	--source-file PCI_INIT_PROGRESS_TRACE_FIX_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pci-init-progress-trace-fix.patch"
if [ "${GIROTRON_PAE:-0}" = 1 ]; then
	set -- "$@" \
		--module-file "MOD02_RS=$MINIX_OBJ/destdir.girotron/service/rs" \
		--module-file "MOD03_PM=$MINIX_OBJ/destdir.girotron/service/pm" \
		--module-file "MOD05_VFS=$MINIX_OBJ/destdir.girotron/service/vfs" \
		--module-file "MOD07_TTY=$MINIX_OBJ/destdir.girotron/service/tty" \
		--module-file "MOD11_INIT=$MINIX_OBJ/girotron-pae-init" \
		--source-file PAE_RS_BOOT_MODULE="$MINIX_OBJ/destdir.girotron/service/rs" \
		--source-file PAE_PM_BOOT_MODULE="$MINIX_OBJ/destdir.girotron/service/pm" \
		--source-file PAE_VFS_BOOT_MODULE="$MINIX_OBJ/destdir.girotron/service/vfs" \
		--source-file PAE_TTY_BOOT_MODULE="$MINIX_OBJ/destdir.girotron/service/tty" \
		--source-file PAE_INIT_BOOT_MODULE="$MINIX_OBJ/girotron-pae-init" \
		--source-file PAE_GIROTRON_RC_SOURCE="$SCRIPT_DIR/minix/releasetools/girotron_x86.rc" \
		--source-file PAE_INIT_DEBUG_NOCTTY_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-girotron-init-noctty-debug.patch" \
		--source-file PAE_INIT_RUNCOM_TRACE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-girotron-init-runcom-trace.patch" \
		--source-file PAE_INIT_SKIP_DTR_DELAY_DIAG_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-girotron-init-skip-dtr-delay-diag.patch" \
		--source-file PAE_INIT_RUNCOM_EXIT_STATUS_DIAG_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-girotron-init-runcom-exit-status-diag.patch" \
		--source-file PAE_CORE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-i386.patch" \
		--source-file PAE_KINFO_ABI_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-kinfo-abi.patch" \
		--source-file PAE_VM_MAPPHYS_WIDTH_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vm-mapphys-width.patch" \
		--source-file PAE_FB_VBE_BAR_FALLBACK_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-fb-vbe-bar-fallback.patch" \
		--source-file PAE_FB_PCI_ACL_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-fb-pci-acl.patch" \
		--source-file PAE_VM_REGION_END_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vm-region-end.patch" \
		--source-file PAE_VM_ONDEMAND_BOOT_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vm-ondemand-boot.patch" \
		--source-file PAE_VBE_PROBE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vbe-probe.patch" \
		--source-file PAE_PROBE_SILENT_INIT_TRACE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-probe-silent-init-trace.patch" \
		--source-file PAE_PROBE_SILENT_STUB_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-probe-silent-stub.patch" \
		--source-file PAE_CR3_PROBE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-probe-cr3-debug.patch" \
		--source-file PAE_FRAMEBUFFER_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-framebuffer-map.patch" \
		--source-file PAE_SERIAL_PROBE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-probe-serial.patch" \
		--source-file PAE_VM_CLICK_INDEX_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vm-click-index.patch" \
		--source-file PAE_VM_ALLOC_DIAGNOSTIC_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vm-alloc-diagnostic.patch" \
		--source-file PAE_VM_SEGV_CONTEXT_DIAG_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vm-segv-context-diag.patch" \
		--source-file PAE_VM_PAGEFAULT_PROBE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vm-pagefault-probe.patch" \
		--source-file PAE_EXCEPTION_SIGSEGV_DIAG_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-exception-sigsegv-diag.patch" \
		--source-file PAE_EXCEPTION_SIGNAL_DELIVERY_FIX_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-exception-signal-delivery-fix.patch" \
		--source-file PAE_PAGEFAULT_CONTEXT_DIAG_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-pagefault-context-diag.patch" \
		--source-file PAE_PAGEFAULT_CONTEXT_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-pagefault-context-debugcon.patch" \
		--source-file PAE_SIGNAL_SOURCE_DIAG_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-signal-source-diag.patch" \
		--source-file PAE_RS_ENDPOINT_DIAG_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-endpoint-diag.patch" \
		--source-file PAE_RS_ENDPOINT_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-endpoint-debugcon.patch" \
		--source-file PAE_RS_ENDPOINT_STATE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-endpoint-state.patch" \
		--source-file PAE_RS_RECEIVE_STATE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-receive-state.patch" \
		--source-file PAE_RS_EXIT_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-exit-debugcon.patch" \
		--source-file PAE_IPC_DEAD_DESTINATION_DIAG_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-ipc-dead-destination-diag.patch" \
		--source-file PAE_RS_UP_STAGE_TRACE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-up-stage-trace.patch" \
		--source-file PAE_RS_UP_TRACE_MAIN="$MINIX_SRC/minix/servers/rs/main.c" \
		--source-file PAE_RS_UP_TRACE_REQUEST="$MINIX_SRC/minix/servers/rs/request.c" \
		--source-file PAE_RS_DEBUGCON_IO_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-debugcon-io.patch" \
		--source-file PAE_RS_UP_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-up-debugcon.patch" \
		--source-file PAE_RS_UP_DEBUGCON_REQUEST="$MINIX_SRC/minix/servers/rs/request.c" \
		--source-file PAE_RS_UP_LABEL_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-up-label-debugcon.patch" \
		--source-file PAE_RS_UP_LABEL_DEBUGCON_REQUEST="$MINIX_SRC/minix/servers/rs/request.c" \
		--source-file PAE_ACPI_STARTUP_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-acpi-startup-debugcon.patch" \
		--source-file PAE_ACPI_STARTUP_DEBUGCON_SOURCE="$MINIX_SRC/minix/drivers/power/acpi/acpi.c" \
		--source-file PAE_ACPI_MAP_FAILED_GUARD_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-acpi-map-failed-guard.patch" \
		--source-file PAE_ACPI_MAP_FAILED_GUARD_SOURCE="$MINIX_SRC/minix/drivers/power/acpi/osminixxf.c" \
		--source-file PAE_ACPI_MAP_FAILED_SENTINEL_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-acpi-map-failed-sentinel.patch" \
		--source-file PAE_RS_UP_REPLY_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-up-reply-debugcon.patch" \
		--source-file PAE_RS_UP_REPLY_DEBUGCON_SOURCE="$MINIX_SRC/minix/servers/rs/main.c" \
		--source-file PAE_RS_DEBUGCON_SYSTEM_CONF="$MINIX_SRC/etc/system.conf" \
		--source-file PAE_RS_START_SERVICE_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-start-service-debugcon.patch" \
		--source-file PAE_RS_START_SERVICE_DEBUGCON_MANAGER="$MINIX_SRC/minix/servers/rs/manager.c" \
		--source-file PAE_RS_START_SERVICE_DEBUGCON_PROTO="$MINIX_SRC/minix/servers/rs/proto.h" \
		--source-file PAE_RS_START_SERVICE_DEBUGCON_REQUEST="$MINIX_SRC/minix/servers/rs/request.c" \
		--source-file PAE_RS_PUBLISH_SERVICE_DEBUGCON_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-rs-publish-service-debugcon.patch" \
		--source-file PAE_RS_PUBLISH_SERVICE_DEBUGCON_MANAGER="$MINIX_SRC/minix/servers/rs/manager.c" \
		--source-file PAE_VFS_WORKER_WAKEUP_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-vfs-worker-lost-wakeup.patch" \
		--source-file PAE_RS_BOOT_TABLE_MAIN="$MINIX_SRC/minix/servers/rs/main.c" \
		--source-file PAE_RS_BOOT_TABLE_TABLE="$MINIX_SRC/minix/servers/rs/table.c" \
		--source-file PAE_SCATTERED_VM_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-vm-scattered-phys.patch" \
		--source-file PAE_MEMORY_MAP_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-memory-map.patch" \
		--source-file PAE_TTY_PHYS_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-pae-tty-phys-address.patch" \
		--source-file DDEKIT_PAE_PHYS_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-ddekit-pae-phys.patch"
fi
if [ "${GIROTRON_AVX:-0}" = 1 ]; then
	set -- "$@" \
		--source-file AVX_XSAVE_PATCH="$SCRIPT_DIR/minix/patches/minix-3.3.0-xsave-avx.patch" \
		--source-file AVX_MINIXAI_KERNELS="$SCRIPT_DIR/minix/lib/libminixai/kernels_avx.c" \
		--source-file AVX_MINIXAI_BODY="$SCRIPT_DIR/minix/lib/libminixai/kernels.inc" \
		--source-file AVX_MINIXAI_DISPATCH="$SCRIPT_DIR/minix/lib/libminixai/dispatch.c" \
		--source-file AVX_MINIXAI_DECLS="$SCRIPT_DIR/minix/lib/libminixai/kernels_impl.h" \
		--source-file AVX_MINIXAI_BUILD_RULES="$SCRIPT_DIR/minix/lib/libminixai/Makefile.inc"
fi
if [ "${GIROTRON_SMP:-0}" = 1 ]; then
	set -- "$@" --feature smp
fi
if [ "${GIROTRON_PAE:-0}" = 1 ]; then
	set -- "$@" --feature pae
fi
if [ "${GIROTRON_AVX:-0}" = 1 ]; then
	set -- "$@" --feature avx
fi
if [ -n "$BOOT_CONFIG_SOURCE" ]; then
	set -- "$@" --boot-config-source "$BOOT_CONFIG_SOURCE"
fi

case "${GIROTRON_PRESERVE_BOOT_CONFIG:-1}" in
	0)
		python3 "$SCRIPT_DIR/_tools/replace_girotron_ramroot.py" \
			"$@" \
			"$REFERENCE_IMAGE" "$TEMP_DIR/ramroot-donor.img" "$OUTPUT_IMAGE"
		;;
	1)
		python3 "$SCRIPT_DIR/_tools/replace_girotron_ramroot.py" \
			--preserve-boot-config "$@" \
			"$REFERENCE_IMAGE" \
			"$TEMP_DIR/ramroot-donor.img" "$OUTPUT_IMAGE"
		;;
	*)
		echo "GIROTRON_PRESERVE_BOOT_CONFIG must be 0 or 1" >&2
		exit 1
		;;
esac
