#!/bin/sh
set -eu

PROJECT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
MINIX_SRC=${1:-${MINIX_SRC:-/root/minix-src}}
GIROTRON_PAE=${GIROTRON_PAE:-1}
GIROTRON_AVX=${GIROTRON_AVX:-1}

if [ ! -f "$MINIX_SRC/minix/Makefile" ] ||
   [ ! -f "$MINIX_SRC/minix/drivers/usb/usbd/Makefile" ]; then
	echo "Not a MINIX source tree: $MINIX_SRC" >&2
	exit 1
fi
case "$GIROTRON_PAE" in
0|1) ;;
*)
	echo "GIROTRON_PAE must be 0 or 1" >&2
	exit 1
	;;
esac
case "$GIROTRON_AVX" in
0|1) ;;
*)
	echo "GIROTRON_AVX must be 0 or 1" >&2
	exit 1
	;;
esac
if [ "$GIROTRON_PAE" = "0" ] &&
   grep -Fq 'vm_map_phys64' "$MINIX_SRC/minix/include/minix/vm.h"; then
	echo "GIROTRON_PAE=0 requires a clean non-PAE MINIX source tree" >&2
	exit 1
fi

copy_missing_tree()
{
	source_dir=$1
	target_dir=$2

	mkdir -p "$target_dir"
	cp -Rn "$source_dir/." "$target_dir/"
}

copy_verified_file()
{
	relative=$1
	source_file=$PROJECT_DIR/$relative
	target_file=$MINIX_SRC/$relative

	if [ -e "$target_file" ]; then
		if ! cmp -s "$source_file" "$target_file"; then
			case $relative in
			minix/drivers/usb/usbd/base/i386/usbd_i386.c)
				if grep -Fq 'forced legacy controller left to the BIOS' "$source_file" &&
				   ! grep -Fq 'forced legacy controller left to the BIOS' "$target_file"; then
					cp -- "$source_file" "$target_file"
					echo "Updated usbd_i386.c forced-legacy guard: $relative"
					return 0
				fi
				if grep -Fq 'USBD: no forced host controller available' "$target_file" &&
				   grep -Fq 'USBD: forced host controller(s) ready' "$target_file" &&
				   ! grep -Fq 'falling back to safe auto policy' "$target_file"; then
					cp -- "$source_file" "$target_file"
					echo "Updated forced-HCD fallback policy: $relative"
					return 0
				fi
				;;
			minix/drivers/usb/usbd/hcd/xhci/xhci.c)
				if grep -Fq 'port_scan_active_reported' "$target_file" &&
				   grep -Fq 'xHCI root-port scan active' "$target_file"; then
					if grep -Fq 'event polling active' "$target_file" &&
					   ! grep -Fq 'XHCI_LEGACY_IRQ_LIMIT' "$target_file"; then
						echo "Using the traced, IRQ-independent xHCI source: $relative"
						return 0
					fi

					echo "The traced xHCI source is missing IRQ-independent polling: $relative" >&2
					return 1
				fi
				;;
			esac
			echo "USB source differs from the packaged version: $relative" >&2
			return 1
		fi
	else
		mkdir -p "$(dirname "$target_file")"
		cp -- "$source_file" "$target_file"
	fi
}

sync_girotron_file()
{
	source_file=$1
	target_file=$2
	old_marker=$3
	new_marker=$4
	allow_override=${5:-0}

	if [ ! -e "$target_file" ]; then
		mkdir -p "$(dirname "$target_file")"
		cp -- "$source_file" "$target_file"
		return 0
	fi
	if [ "$allow_override" = "1" ]; then
		cp -- "$source_file" "$target_file"
		echo "Using explicit GiroTron source override: $target_file"
		return 0
	fi
	if cmp -s "$source_file" "$target_file"; then
		return 0
	fi
	if grep -Fq "$new_marker" "$target_file"; then
		echo "Updated GiroTron file differs from the packaged version: $target_file" >&2
		return 1
	fi
	if ! grep -Fq "$old_marker" "$target_file"; then
		echo "Unrecognized GiroTron file; refusing to overwrite: $target_file" >&2
		return 1
	fi
	cp -- "$source_file" "$target_file"
	echo "Updated GiroTron source: $target_file"
}

remove_usb_storage_reentrant_traces()
{
	source_file=$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c
	patch_file=$PROJECT_DIR/minix/patches/minix-3.3.0-usb-storage-remove-reentrant-traces.patch

	if ! grep -Eq 'block transfer read callback returned|blockdriver cleanup callback reached' \
		"$source_file"; then
		return 0
	fi
	if ! (cd "$MINIX_SRC" &&
		patch --dry-run --batch -p1 < "$patch_file") \
		>/dev/null 2>&1; then
		echo "Cannot safely remove reentrant USB storage diagnostics" >&2
		return 1
	fi
	(cd "$MINIX_SRC" && patch --batch -p1 < "$patch_file")
	if grep -Eq 'block transfer read callback returned|blockdriver cleanup callback reached' \
		"$source_file"; then
		echo "Reentrant USB storage diagnostics remain in $source_file" >&2
		return 1
	fi
	echo "Removed reentrant USB storage diagnostics"
}

remove_usb_storage_reentrant_traces

apply_patch_file()
{
	patch_name=$1
	patch_file=$PROJECT_DIR/minix/patches/$patch_name
	patch_options=

	if [ "$patch_name" = "minix-3.3.0-pci-init-debugcon.patch" ]; then
		if grep -Fq 'PCI_INIT %s=%d' \
		    "$MINIX_SRC/minix/drivers/bus/pci/pci.c" &&
		    grep -Fq 'sys_outb(0xe9' \
		    "$MINIX_SRC/minix/drivers/bus/pci/pci.c"; then
			echo "Already applied: $patch_name"
		elif (cd "$MINIX_SRC" &&
		    patch --dry-run --batch -p1 < "$patch_file"); then
			(cd "$MINIX_SRC" && patch --batch -p1 < "$patch_file")
			echo "Applied: $patch_name"
		else
			echo "Cannot apply $patch_name; inspect the PCI source for conflicts." >&2
			return 1
		fi
		return 0
	fi

	if [ "$patch_name" = "minix-3.3.0-girotron-boot-default.patch" ] &&
	    [ "${GIROTRON_PRESERVE_BOOT_CONFIG:-0}" = "1" ]; then
		echo "Preserving the reference boot configuration; skipping donor default-menu edits"
		return 0
	fi

	if [ "$patch_name" = "minix-3.3.0-girotron-vga-console.patch" ] &&
	    [ "${GIROTRON_PRESERVE_BOOT_CONFIG:-0}" = "1" ]; then
		echo "Preserving the reference boot configuration; skipping donor console-menu edits"
		return 0
	fi

	if [ "$patch_name" = "minix-3.3.0-girotron-direct-imgrd-root.patch" ] &&
	    [ "${GIROTRON_PRESERVE_BOOT_CONFIG:-0}" = "1" ]; then
		if patch_marker_present "$patch_name"; then
			echo "Already applied: $patch_name"
		elif git -C "$MINIX_SRC" apply \
		    --exclude=releasetools/release.functions \
		    --check "$patch_file"; then
			git -C "$MINIX_SRC" apply \
			    --exclude=releasetools/release.functions "$patch_file"
			echo "Applied direct imgrd root handling; retained reference boot menu"
		else
			echo "Cannot apply direct imgrd root handling." >&2
			return 1
		fi
		return 0
	fi

	if [ "$patch_name" = "minix-3.3.0-girotron-boot-diagnostics.patch" ]; then
		if [ "${GIROTRON_PRESERVE_BOOT_CONFIG:-0}" = "1" ]; then
			echo "Preserving the reference boot configuration; skipping donor menu edits"
			return 0
		fi
		python3 - "$MINIX_SRC/releasetools/release.functions" "$PROJECT_DIR" <<'PY'
import hashlib
import os
import re
import sys
from datetime import datetime
from pathlib import Path

path = Path(sys.argv[1])
project_dir = Path(sys.argv[2])
contents = path.read_text()
diagnostic_build = os.environ.get("GIROTRON_IMGRD_DIAGNOSTICS") == "1"
usb_io_test_build = os.environ.get("USB_IO_TEST") == "1"
default_entry = "2" if usb_io_test_build else (
    "5" if diagnostic_build else "1"
)
known_menu_anchors = (
    "menu=Iniciar GiroTron:",
    "menu=Console MINIX (login):",
    "menu=1 - GiroTron",
    "menu=2 - USB experimental",
    "menu=1 - Diagnostico da raiz MINIX (VGA;",
)
if not any(contents.count(anchor) == 1 for anchor in known_menu_anchors):
    raise SystemExit("Unexpected GiroTron boot entry; refusing to edit")
if sum(contents.count("default=%d\n" % number)
       for number in (1, 2, 3, 4, 5)) != 1:
    raise SystemExit("Unexpected GiroTron boot default; refusing to edit")

source_digest = hashlib.sha256()
for relative in (
    "minix/releasetools/girotron_x86.rc",
    "minix/commands/girotron/girotron.c",
    "minix/commands/girotron/girotron_desktop.c",
    "minix/commands/girotron/girotron_ipc_client.c",
    "minix/include/minix/girotron_hdc.h",
    "minix/include/minix/girotron_hdc_raw.h",
    "minix/include/minix/girotron_hdc_region.h",
    "minix/include/minix/girotron_ipc.h",
    "minix/include/minix/minixai.h",
    "minix/servers/girotron/main.c",
    "minix/servers/girotron/store.c",
    "minix/servers/girotron/raw_device.c",
    "minix/servers/girotron/raw_device.h",
    "minix/servers/girotron/girotron_hdc_raw.c",
    "minix/servers/girotron/girotron_hdc_region.c",
    "minix/lib/libminixai/kernel_test.h",
    "minix/lib/libminixai/kernel_test.c",
    "minix/servers/minixai_kernel_test/Makefile",
    "minix/servers/minixai_kernel_test/main.c",
    "minix/usr.bin/minixai/minixai.c",
    "minix/drivers/usb/usb_hid/Makefile",
    "minix/drivers/usb/usb_hid/usb_hid.c",
    "minix/drivers/usb/usb_hid/usb_hid.conf",
    "minix/drivers/usb/usb_hid/usb_hid.cfg",
    "minix/patches/minix-3.3.0-girotron-boot-diagnostics.patch",
    "minix/patches/minix-3.3.0-sys-ai.patch",
    "minix/patches/minix-3.3.0-sys-ai-windows.patch",
    "minix/patches/minix-3.3.0-sys-ai-vm-config.patch",
    "minix/patches/minix-3.3.0-sys-ai-self-migration.patch",
    "minix/patches/minix-3.3.0-sys-ai-self-migration-trace.patch",
    "minix/patches/minix-3.3.0-sys-ai-self-migration-preempt.patch",
    "minix/patches/minix-3.3.0-sys-ai-fpu-migration.patch",
    "minix/patches/minix-3.3.0-sys-ai-single-wakeup.patch",
    "minix/patches/minix-3.3.0-sys-ai-deferred-handoff.patch",
    "minix/patches/minix-3.3.0-sys-ai-service.patch",
    "minix/patches/minix-3.3.0-xsave-avx.patch",
    "minix/patches/minix-3.3.0-pae-i386.patch",
    "minix/patches/minix-3.3.0-pae-kinfo-abi.patch",
    "minix/patches/minix-3.3.0-pae-rs-endpoint-diag.patch",
    "minix/patches/minix-3.3.0-pae-rs-endpoint-debugcon.patch",
    "minix/patches/minix-3.3.0-pae-rs-endpoint-state.patch",
    "minix/patches/minix-3.3.0-pae-rs-receive-state.patch",
    "minix/patches/minix-3.3.0-pae-rs-exit-debugcon.patch",
    "minix/patches/minix-3.3.0-pae-ipc-dead-destination-diag.patch",
    "minix/patches/minix-3.3.0-pae-rs-up-stage-trace.patch",
    "minix/patches/minix-3.3.0-pae-rs-debugcon-io.patch",
    "minix/patches/minix-3.3.0-pae-rs-up-debugcon.patch",
    "minix/patches/minix-3.3.0-input-init-trace.patch",
    "minix/patches/minix-3.3.0-pae-rs-up-label-debugcon.patch",
    "minix/patches/minix-3.3.0-pae-acpi-startup-debugcon.patch",
    "minix/patches/minix-3.3.0-pae-acpi-map-failed-guard.patch",
    "minix/patches/minix-3.3.0-pae-acpi-map-failed-sentinel.patch",
    "minix/patches/minix-3.3.0-pae-rs-up-reply-debugcon.patch",
    "minix/patches/minix-3.3.0-pae-rs-start-service-debugcon.patch",
    "minix/patches/minix-3.3.0-pae-rs-publish-service-debugcon.patch",
    "minix/patches/minix-3.3.0-pae-vm-mapphys-width.patch",
    "minix/patches/minix-3.3.0-pae-fb-vbe-bar-fallback.patch",
    "minix/patches/minix-3.3.0-pae-fb-pci-acl.patch",
    "minix/patches/minix-3.3.0-pae-vm-region-end.patch",
    "minix/patches/minix-3.3.0-pae-probe-silent-init-trace.patch",
    "minix/patches/minix-3.3.0-pae-probe-silent-stub.patch",
    "minix/patches/minix-3.3.0-pae-framebuffer-map.patch",
    "minix/patches/minix-3.3.0-pae-probe-serial.patch",
    "minix/patches/minix-3.3.0-pae-vm-scattered-phys.patch",
    "minix/patches/minix-3.3.0-vfs-worker-lost-wakeup.patch",
    "minix/patches/minix-3.3.0-pae-memory-map.patch",
    "minix/patches/minix-3.3.0-pae-tty-phys-address.patch",
    "minix/patches/minix-3.3.0-ddekit-pae-phys.patch",
    "minix/patches/minix-3.3.0-pm-exit-trace.patch",
    "minix/patches/minix-3.3.0-pm-exit-trace-diagctl.patch",
    "minix/patches/minix-3.3.0-smp-acpi-init-order.patch",
    "minix/patches/minix-3.3.0-smp-acpi-split-init.patch",
    "minix/patches/minix-3.3.0-smp-ap-idt-copy.patch",
    "minix/patches/minix-3.3.0-smp-percpu-entry-msr.patch",
    "minix/patches/minix-3.3.0-smp-entry-stack-sync.patch",
    "minix/patches/minix-3.3.0-smp-ap-boot-stages.patch",
    "minix/patches/minix-3.3.0-smp-enable-apic-default.patch",
    "minix/patches/minix-3.3.0-girotron-ramdisk-storage-deferred.patch",
    "minix/patches/minix-3.3.0-girotron-ramdisk-acpi-required.patch",
    "minix/patches/minix-3.3.0-imgrd-visible-iovec-diagnostic.patch",
    "minix/patches/minix-3.3.0-imgrd-all-requests-console.patch",
    "minix/patches/minix-3.3.0-imgrd-iovec-validation-diagnostic.patch",
    "minix/patches/minix-3.3.0-imgrd-iovec-einval-fallback.patch",
    "minix/patches/minix-3.3.0-usb-storage-capacity.patch",
    "minix/patches/minix-3.3.0-usb-storage-callback-rate-limit.patch",
    "minix/patches/minix-3.3.0-usb-storage-read-progress-trace.patch",
    "minix/patches/minix-3.3.0-usb-storage-read-stage-trace.patch",
    "minix/patches/minix-3.3.0-usb-storage-multi-device.patch",
    "minix/patches/minix-3.3.0-xhci-multi-device.patch",
    "minix/patches/minix-3.3.0-xhci-phase0-guard.patch",
    "minix/patches/minix-3.3.0-xhci-transfer-event-trace.patch",
    "minix/patches/minix-3.3.0-xhci-event-lock.patch",
    "minix/patches/minix-3.3.0-xhci-pci-deinit-prototype.patch",
    "minix/patches/minix-3.3.0-hcd-interrupt-interval.patch",
    "minix/patches/minix-3.3.0-xhci-interrupt-interval.patch",
    "minix/patches/minix-3.3.0-usbd-event-guard.patch",
    "minix/patches/minix-3.3.0-usbd-scheduler-init-order.patch",
    "minix/patches/minix-3.3.0-usb-console-trace-noop.patch",
    "minix/patches/minix-3.3.0-usbd-enable-serial-trace.patch",
    "minix/patches/minix-3.3.0-usbd-active-trace.patch",
    "minix/patches/minix-3.3.0-usb-register-ep-perm-trace.patch",
    "minix/patches/minix-3.3.0-usb-async-driver-announce.patch",
    "minix/patches/minix-3.3.0-ddekit-usb-queue-before-init.patch",
    "minix/patches/minix-3.3.0-ddekit-usb-input-queue-range.patch",
    "minix/patches/minix-3.3.0-ddekit-usb-device-connect-serialization.patch",
    "minix/patches/minix-3.3.0-usb-dispatch-trace.patch",
    "minix/patches/minix-3.3.0-devmand-dispatch-trace.patch",
    "minix/patches/minix-3.3.0-usb-storage-mfs-ipc.patch",
    "minix/patches/minix-3.3.0-devmand-async-driver-start.patch",
    "minix/patches/minix-3.3.0-usb-hid-dispatch-fix.patch",
    "minix/patches/minix-3.3.0-usb-forced-legacy-optin.patch",
    "minix/patches/minix-3.3.0-devmand-match-specificity.patch",
    "minix/patches/minix-3.3.0-mfs-vfs-grant-error-context.patch",
    "minix/patches/minix-3.3.0-mfs-vfs-request-trace.patch",
    "minix/patches/minix-3.3.0-mfs-trace-no-vfs-reentry.patch",
    "minix/patches/minix-3.3.0-vbe-rgb565.patch",
    "minix/patches/apply-girotron-minix-patches.sh",
    "Build-GiroTron-RAMRoot-Image.sh",
    "Build-GiroTron-USB-Image.sh",
):
    source_path = project_dir / relative
    source_digest.update(relative.encode("utf-8") + b"\0")
    source_digest.update(source_path.read_bytes())
kernel_binary = os.environ.get("KERNEL_BINARY")
if kernel_binary:
    kernel_path = Path(kernel_binary)
    if not kernel_path.is_file():
        raise SystemExit("Kernel override not found: " + kernel_binary)
    source_digest.update(b"KERNEL_BINARY\0")
    source_digest.update(kernel_path.read_bytes())
build_id = datetime.now().strftime("%Y%m%d") + "-" + source_digest.hexdigest()[:8]

banners = (
    "banner=Carregando GiroTron. Tela pode ficar preta ate o desktop.",
    "banner=Tempo de carga estimado: ate 5 minutos.",
)
banner_separator = "banner================================================================================\n"
if contents.count(banner_separator) != 1:
    raise SystemExit("Unexpected boot banner layout; refusing to edit")
contents = re.sub(r"(?m)^banner=GIROTRON BUILD ID:.*\n?", "", contents)
contents = re.sub(
    r"(?m)^banner=(?:Carregando GiroTron\. Tela pode ficar preta ate o desktop\.|"
    r"Tempo de carga estimado: ate 5 minutos\.)\n?",
    "",
    contents,
)
contents = contents.replace(
    banner_separator,
    "banner=GIROTRON BUILD ID: " + build_id + "\n" +
    "\n".join(banners) + "\n" + banner_separator,
    1,
)
if any(banner not in contents for banner in banners):
    raise SystemExit("Failed to add boot progress banner")
if contents.count("timeout=3\n") == 1:
    contents = contents.replace("timeout=3\n", "timeout=10\n", 1)
elif contents.count("timeout=10\n") != 1:
    raise SystemExit("Unexpected boot-menu timeout; refusing to edit")

entries = (
    "menu=1 - GiroTron Desktop (VBE; host USB desativado):"
    "vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=tty00 "
    "girotron_vbe=yes",
    "menu=2 - USB experimental (xHCI; HDC desativado; sem escrita no boot):"
    "vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=tty00 "
    "girotron_vbe=yes girotron_usb_experimental=yes",
    "menu=3 - Shell MINIX (login; host USB desativado):multiboot /kernel "
    "rootdevname=imgrd console=console girotron_console_login=yes",
    "menu=4 - GiroTron Desktop reduzido (VBE 800x600x16; host USB desativado):"
    "vesa 800x600x16;multiboot /kernel "
    "rootdevname=imgrd console=tty00 girotron_vbe=yes",
)
if diagnostic_build:
    entries += (
        "menu=5 - Diagnostico imgrd (VGA; sem VBE/HDC/USB):multiboot "
        "/kernel rootdevname=imgrd console=console girotron_vga_diagnostic=yes",
    )
expected_menu_entries = len(entries)
menu_prefixes = (
    "menu=Console MINIX (login):",
    "menu=Iniciar GiroTron:",
    "menu=GiroTron Desktop (VBE; HDC desligado):",
    "menu=1 - GiroTron",
    "menu=2 - USB experimental",
    "menu=2 - Shell MINIX",
    "menu=3 - Shell MINIX",
    "menu=3 - GiroTron interface reduzida",
    "menu=3 - GiroTron (VBE reduzido 800x600x16",
    "menu=4 - GiroTron Desktop reduzido",
    "menu=4 - Diagnostico imgrd",
    "menu=5 - Diagnostico imgrd",
    "menu=1 - Diagnostico da raiz MINIX",
    "menu=3 - Diagnostico VGA",
    "menu=4 - Seguro VBE",
    "menu=5 - HDC opt-in",
    "menu=Modo seguro",
    "menu=GiroTron - diagnostico VGA",
    "menu=Diagnostico VGA",
    "menu=GiroTron - HDC opt-in",
    "menu=Editar opcoes de boot:edit",
    "menu=Edit GiroTron boot options:edit",
)
lines = [
    line for line in contents.splitlines()
    if not line.startswith(menu_prefixes)
]
contents = "\n".join(lines) + "\n"
contents = re.sub(
    r"(?m)^default=[1-5]\n",
    "default=" + default_entry + "\n" + "\n".join(entries) + "\n",
    contents,
    count=1,
)
if any(entry not in contents for entry in entries):
    raise SystemExit("Failed to add all GiroTron boot menu entries")
if len([line for line in contents.splitlines() if line.startswith("menu=")]) != expected_menu_entries:
    raise SystemExit(
        "Expected %d GiroTron boot menu entries" % expected_menu_entries
    )
if not contents.split("default=" + default_entry + "\n", 1)[1].startswith(
    entries[0] + "\n"
):
    raise SystemExit("GiroTron must be the default boot entry")
path.write_text(contents)
PY
		return 0
	fi

	case $patch_name in
	minix-3.3.0-girotron-ramroot-progress.patch|\
	minix-3.3.0-girotron-ramroot-read-progress.patch|\
	minix-3.3.0-girotron-ramroot-read-completion.patch|\
	minix-3.3.0-girotron-ramroot-fsmod.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-girotron-vbe-deferred.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-pae-probe-serial.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-girotron-hide-fb-bootlogo.patch)
		patch_options=--unidiff-zero
		;;
	minix-3.3.0-vbe-rgb565.patch)
		patch_options="--recount --ignore-whitespace --exclude=minix/drivers/video/fb/fb.c"
		;;
	minix-3.3.0-usbd-root-ports.patch)
		# The generic HCD core already has root-port handling in this tree.
		patch_options=--exclude=minix/drivers/usb/usbd/hcd/hcd.c
		;;
	minix-3.3.0-usbd-i386-config.patch)
		# usbd.conf already has the xHCI configuration; apply the missing Makefile hunk.
		patch_options=--exclude=minix/drivers/usb/usbd/usbd.conf
		;;
	minix-3.3.0-girotron-raw-headers.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-girotron-vga-console.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-girotron-branding.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-girotron-desktop-ready.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-usbd-startup-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-event-guard.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-scheduler-init-order.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-xhci-multi-device.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-xhci-phase0-guard.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-xhci-transfer-event-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-xhci-event-lock.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-active-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-trace-stdio.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-uhci-control-completion.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-enable-serial-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-register-ep-perm-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-async-driver-announce.patch|\
	minix-3.3.0-ddekit-usb-queue-before-init.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-ddekit-usb-device-connect-serialization.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-dispatch-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-devmand-dispatch-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-hid-dispatch-fix.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-devmand-match-specificity.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-post-hcd-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-xhci-port-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-xhci-register-order.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-xhci-enum-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-enumeration-progress-trace-v2.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-set-address-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-control-wait-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-xhci-endpoint-direct-dispatch.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usbd-xhci-bulk-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-diagnostic-output.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-endpoint-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-parser-diagnostic-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-config-length.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-capacity.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-safecopy-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-block-transfer-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-callback-rate-limit.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-mfs-block-safecopy-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-mfs-block-safecopy-serial-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-mfs-bdev-request-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-mfs-trace-no-vfs-reentry.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-usb-storage-read-progress-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-read-stage-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-storage-multi-device.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-usb-console-trace-noop.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-imgrd-visible-iovec-diagnostic.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-imgrd-all-requests-console.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-imgrd-iovec-einval-fallback.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-imgrd-iovec-validation-diagnostic.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-mfs-vfs-grant-error-context.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-mfs-vfs-request-trace.patch)
		patch_options="--recount --ignore-whitespace"
		;;
	minix-3.3.0-girotron-ramroot-vfs-mount-progress.patch)
		patch_options=--ignore-whitespace
		;;
	minix-3.3.0-vfs-worker-lost-wakeup.patch)
		patch_options=--ignore-whitespace
		;;
	esac

		if [ "$patch_name" = "minix-3.3.0-pae-vm-ondemand-boot.patch" ]; then
			if grep -Fq 'execi->allocmem_prealloc_junk = libexec_alloc_vm_prealloc;' \
			    "$MINIX_SRC/minix/servers/vm/main.c" &&
			   grep -Fq 'execi->allocmem_prealloc_cleared = libexec_alloc_vm_ondemand;' \
			    "$MINIX_SRC/minix/servers/vm/main.c"; then
				echo "Already applied: $patch_name"
			elif (cd "$MINIX_SRC" && patch --dry-run --batch -p1 < "$patch_file"); then
				(cd "$MINIX_SRC" && patch --batch -p1 < "$patch_file")
				echo "Applied: $patch_name"
			else
				echo "Cannot apply $patch_name; inspect the MINIX tree for conflicts." >&2
				return 1
			fi
			return 0
		fi

		if [ "$patch_name" = "minix-3.3.0-usbd-xhci-port-trace.patch" ] &&
		    grep -Fq 'xHCI root-port scan active' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		    ! grep -Fq 'DDEKit USB callbacks registered' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd_ddekit.c"; then
			if git -C "$MINIX_SRC" apply \
			    --include=minix/drivers/usb/usbd/base/usbd.c \
			    --include=minix/drivers/usb/usbd/include/usbd/usbd_common.h \
			    --include=minix/drivers/usb/usbd/hcd/hcd_ddekit.c \
			    --check "$patch_file"; then
				git -C "$MINIX_SRC" apply \
				    --include=minix/drivers/usb/usbd/base/usbd.c \
				    --include=minix/drivers/usb/usbd/include/usbd/usbd_common.h \
				    --include=minix/drivers/usb/usbd/hcd/hcd_ddekit.c \
				    "$patch_file"
				echo "Applied remaining xHCI trace hunks: $patch_name"
				return 0
			fi
			echo "Cannot apply remaining xHCI trace hunks: $patch_name" >&2
			return 1
		fi

		if [ "$patch_name" = "minix-3.3.0-ddekit-usb-input-queue-range.patch" ]; then
			if patch_marker_present "$patch_name"; then
				echo "Already applied: $patch_name"
			elif (cd "$MINIX_SRC" && patch --binary --dry-run --batch -p1 < "$patch_file"); then
				(cd "$MINIX_SRC" && patch --binary --batch -p1 < "$patch_file")
				echo "Applied: $patch_name"
			else
				echo "Cannot apply $patch_name; inspect the MINIX tree for conflicts." >&2
				return 1
			fi
			return 0
		fi

		if [ "$patch_name" = "minix-3.3.0-pae-vm-scattered-phys.patch" ]; then
			if patch_marker_present "$patch_name"; then
				echo "Already applied: $patch_name"
			elif (cd "$MINIX_SRC" && patch --binary --dry-run --batch -p1 < "$patch_file"); then
				(cd "$MINIX_SRC" && patch --binary --batch -p1 < "$patch_file")
				echo "Applied: $patch_name"
			else
				echo "Cannot apply $patch_name; inspect the MINIX tree for conflicts." >&2
				return 1
			fi
			return 0
		fi

		if [ "$patch_name" = "minix-3.3.0-girotron-vbe-handoff.patch" ]; then
			if patch_marker_present "$patch_name"; then
				echo "Already applied: $patch_name"
			elif git -C "$MINIX_SRC" apply \
			    --exclude=minix/drivers/video/fb/fb.c \
			    --exclude=releasetools/release.functions \
			    --check "$patch_file"; then
				git -C "$MINIX_SRC" apply \
				    --exclude=minix/drivers/video/fb/fb.c \
				    --exclude=releasetools/release.functions \
				    "$patch_file"
				echo "Applied VBE handoff; retained the existing framebuffer frontend and boot configuration"
			else
				echo "Cannot apply remaining VBE handoff hunks." >&2
				return 1
			fi
			return 0
		fi

		if [ "$patch_name" = "minix-3.3.0-girotron-ramroot.patch" ]; then
			if patch_marker_present "$patch_name"; then
				echo "Already applied: $patch_name"
			elif git -C "$MINIX_SRC" apply \
			    --exclude=releasetools/release.functions \
			    --check "$patch_file"; then
				git -C "$MINIX_SRC" apply \
				    --exclude=releasetools/release.functions \
				    "$patch_file"
				echo "Applied RAM-root support; retained the existing release menu"
			else
				echo "Cannot apply remaining RAM-root hunks." >&2
				return 1
			fi
			return 0
		fi

	if [ "$patch_name" = "minix-3.3.0-girotron-smp-max-cpus.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-ap-startup-tsc-timeout.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-ap-startup-poll-bound.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-ap-startup-no-tsc.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-init-sipi-protocol.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-target-init-deassert.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-acpi-init-order.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-acpi-split-init.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-ap-idt-copy.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-percpu-entry-msr.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-entry-stack-sync.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-ap-boot-stages.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-smp-enable-apic-default.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-windows.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-vm-config.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-self-migration.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-self-migration-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-self-migration-preempt.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-fpu-migration.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-single-wakeup.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-deferred-handoff.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-sys-ai-service.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-xsave-avx.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-ddekit-pae-phys.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pm-exit-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pm-exit-trace-diagctl.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pci-sys-getmachine-diagnostic.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pci-sys-getmachine-error-propagation.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pci-init-stage-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pci-init-progress-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pci-init-progress-trace-fix.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pci-acpi-endpoint-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pci-init-trace-libc.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pci-acl-error-propagation.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-girotron-ramdisk-acpi-required.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pckbd-io-error-guards.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-devmand-usb-driver-start-check.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-devmand-async-driver-start.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-usb-storage-config-length.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-usb-storage-read-stage-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-vm-click-index.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-vm-alloc-diagnostic.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-exception-sigsegv-diag.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-exception-signal-delivery-fix.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-signal-source-diag.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-endpoint-diag.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-endpoint-debugcon.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-endpoint-state.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-receive-state.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-exit-debugcon.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-ipc-dead-destination-diag.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-up-stage-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-debugcon-io.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-up-debugcon.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-input-init-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-input-main-trace.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-usbd-restart-init.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-up-label-debugcon.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-acpi-startup-debugcon.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-acpi-map-failed-guard.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-acpi-map-failed-sentinel.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-up-reply-debugcon.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-start-service-debugcon.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-rs-publish-service-debugcon.patch" ] ||
	    [ "$patch_name" = "minix-3.3.0-pae-tty-phys-address.patch" ]; then
		if patch_marker_present "$patch_name"; then
			echo "Already applied: $patch_name"
		elif [ "$patch_name" = "minix-3.3.0-pci-init-progress-trace-fix.patch" ]; then
			if (cd "$MINIX_SRC" && patch --forward --dry-run --batch -p1 < "$patch_file"); then
				(cd "$MINIX_SRC" && patch --forward --batch -p1 < "$patch_file")
				echo "Applied: $patch_name"
			else
				echo "Cannot apply $patch_name; inspect the MINIX tree for conflicts." >&2
				return 1
			fi
		elif (cd "$MINIX_SRC" && patch --dry-run --batch -p1 < "$patch_file"); then
			(cd "$MINIX_SRC" && patch --batch -p1 < "$patch_file")
			echo "Applied: $patch_name"
		else
			echo "Cannot apply $patch_name; inspect the MINIX tree for conflicts." >&2
			return 1
		fi
		return 0
	fi

	if git -C "$MINIX_SRC" apply $patch_options --reverse --check "$patch_file" \
	    >/dev/null 2>&1; then
		echo "Already applied: $patch_name"
	elif patch_marker_present "$patch_name"; then
		echo "Already applied with subsequent edits: $patch_name"
	elif git -C "$MINIX_SRC" apply $patch_options --check "$patch_file"; then
		git -C "$MINIX_SRC" apply $patch_options "$patch_file"
		echo "Applied: $patch_name"
	else
		echo "Cannot apply $patch_name; inspect the MINIX tree for conflicts." >&2
		return 1
	fi
}

usb_queue_registered_before_init()
{
	awk '
		/^int ddekit_usb_init/ { in_init = 1 }
		in_init && /ddekit_minix_create_msg_q\(USB_BASE,/ { queue = NR }
		in_init && index($0, "USB_BASE + 0xff)") { range = NR }
		in_init && /usb_init\("dde"\)/ { init = NR }
		in_init && /_ddekit_usb_thread\(mq\)/ { dispatch = NR }
		in_init && /^}/ { done = 1; exit }
		END {
			if (!done || !(queue > 0 && queue < range &&
			    range < init && init < dispatch))
				exit 1
		}
	' "$MINIX_SRC/minix/lib/libddekit/src/usb_client.c"
}

patch_marker_present()
{
	case $1 in
	minix-3.3.0-usb-forced-legacy-optin.patch)
		grep -Fq 'forced legacy controller left to the BIOS' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/i386/usbd_i386.c"
		;;
	minix-3.3.0-girotron-smp-max-cpus.patch)
		grep -Fq '#define CONFIG_MAX_CPUS	4' \
			"$MINIX_SRC/minix/kernel/kernel.h" &&
		grep -Fq '#define CONFIG_MAX_CPUS	4' \
			"$MINIX_SRC/minix/kernel/arch/i386/include/archconst.h"
		;;
	minix-3.3.0-smp-ap-startup-tsc-timeout.patch)
		grep -Fq 'if (ncpus <= 1)' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		grep -Fq 'startup_polls = 0;' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		! grep -Fq 'read_tsc_64(&current_tsc)' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c"
		;;
	minix-3.3.0-smp-ap-startup-poll-bound.patch)
		grep -Fq 'unsigned long startup_polls;' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		grep -Fq '++startup_polls < 50000000UL' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c"
		;;
	minix-3.3.0-smp-ap-startup-no-tsc.patch)
		grep -Fq 'while (ap_cpu_ready != cpu &&' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		grep -Fq 'arch_pause();' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		! grep -Fq 'read_tsc_64(&current_tsc)' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c"
		;;
	minix-3.3.0-smp-init-sipi-protocol.patch)
		grep -Fq 'static int lapic_wait_icr_delivery(void)' \
			"$MINIX_SRC/minix/kernel/arch/i386/apic.c" &&
		grep -Fq 'APIC_ICR_DEST_ALL_BUT_SELF |' \
			"$MINIX_SRC/minix/kernel/arch/i386/apic.c" &&
		grep -Fq 'APIC_ICR_DM_INIT | APIC_ICR_TM_LEVEL);' \
			"$MINIX_SRC/minix/kernel/arch/i386/apic.c" &&
		! grep -Fq 'APIC_ICR_LEVEL_ASSERT |APIC_ICR_DM_STARTUP' \
			"$MINIX_SRC/minix/kernel/arch/i386/apic.c"
		;;
	minix-3.3.0-smp-target-init-deassert.patch)
		grep -Fq '/* Deassert INIT only for the target APIC. */' \
			"$MINIX_SRC/minix/kernel/arch/i386/apic.c" &&
		grep -Fq 'lapic_write(LAPIC_ICR2, cpuid2apicid[cpu] << 24);' \
			"$MINIX_SRC/minix/kernel/arch/i386/apic.c" &&
		grep -Fq 'lapic_write(LAPIC_ICR1, APIC_ICR_DM_INIT | APIC_ICR_TM_LEVEL);' \
			"$MINIX_SRC/minix/kernel/arch/i386/apic.c"
		;;
	minix-3.3.0-smp-acpi-init-order.patch)
		awk '
			/^void smp_init/ { in_smp = 1 }
			in_smp && /acpi_init\(\);/ { acpi = NR }
			in_smp && /discover_cpus\(\)/ { discover = NR }
			in_smp && /^}/ { exit }
			END {
				if (!(acpi > 0 && discover > acpi))
					exit 1
			}
		' "$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c"
		;;
	minix-3.3.0-smp-enable-apic-default.patch)
		grep -Fq '#ifdef CONFIG_SMP' \
			"$MINIX_SRC/minix/kernel/main.c" &&
		grep -Fq 'config_no_apic = 0;' \
			"$MINIX_SRC/minix/kernel/main.c"
		;;
	minix-3.3.0-smp-acpi-split-init.patch)
		grep -Fq 'void acpi_init_poweroff(void)' \
			"$MINIX_SRC/minix/kernel/arch/i386/acpi.c" &&
		! grep -Fq 'acpi_init_poweroff();' \
			"$MINIX_SRC/minix/kernel/arch/i386/acpi.c" &&
		grep -Fq 'acpi_init_poweroff();' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c"
		;;
	minix-3.3.0-smp-ap-idt-copy.patch)
		grep -Fq 'memcpy(&__ap_idt_tab, idt, sizeof(idt));' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c"
		;;
	minix-3.3.0-smp-percpu-entry-msr.patch)
		grep -Fq 'void tss_init_cpu_entry(unsigned cpu)' \
			"$MINIX_SRC/minix/kernel/arch/i386/protect.c" &&
		grep -Fq 'tss_init_cpu_entry(cpu);' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		grep -Fq 'void tss_init_cpu_entry(unsigned cpu);' \
			"$MINIX_SRC/minix/kernel/arch/i386/include/arch_proto.h"
		;;
	minix-3.3.0-smp-entry-stack-sync.patch)
		grep -Fq 'static void sync_syscall_stacks(void)' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		grep -Fq 'k_percpu_stacks[cpu] = tss[cpu].sp0;' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c"
		;;
	minix-3.3.0-smp-ap-boot-stages.patch)
		grep -Fq 'volatile u32_t girotron_smp_ap_startup_stage[CONFIG_MAX_CPUS];' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		grep -Fq 'SMP_AP_BOOT_LOCK_ACQUIRED' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c" &&
		grep -Fq 'SMP_AP_BOOT_TIMER_READY' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_smp.c"
		;;
	minix-3.3.0-sys-ai.patch)
		grep -Fq '(KERNEL_CALL + 58)' \
			"$MINIX_SRC/minix/include/minix/com.h" &&
		grep -Fq 'uint64_t phys_high;' \
			"$MINIX_SRC/minix/include/minix/ipc.h" &&
		grep -Fq 'uint8_t padding[12];' \
			"$MINIX_SRC/minix/include/minix/ipc.h" &&
		grep -Fq 'INCS+=	minixai.h' \
			"$MINIX_SRC/minix/include/minix/Makefile" &&
		grep -Fq 'typedef struct __attribute__((packed)) minixai_query {' \
			"$MINIX_SRC/minix/include/minix/minixai.h" &&
		grep -Fq 'int sys_ai(unsigned int request, int cpu, struct minixai_query *query)' \
			"$MINIX_SRC/minix/lib/libsys/sys_ai.c" &&
		grep -Fq 'int do_ai(struct proc *caller, message *m_ptr)' \
			"$MINIX_SRC/minix/kernel/system/do_ai.c"
		;;
	minix-3.3.0-sys-ai-windows.patch)
		grep -Fq '#define VM_AI_WINDOW' \
			"$MINIX_SRC/minix/include/minix/com.h" &&
		grep -Fq 'int do_ai_window(message *m)' \
			"$MINIX_SRC/minix/servers/vm/proto.h" &&
		grep -Fq 'case AI_SLIDE_WINDOW:' \
			"$MINIX_SRC/minix/servers/vm/mmap.c" &&
		grep -Fq 'sys_ai_window(unsigned int request' \
			"$MINIX_SRC/minix/lib/libsys/sys_ai_window.c"
		;;
	minix-3.3.0-sys-ai-vm-config.patch)
		grep -Eq '^[[:space:]]*\{[[:space:]]*"AI_WINDOW",[[:space:]]*VM_AI_WINDOW[[:space:]]*\},' \
			"$MINIX_SRC/minix/commands/service/parse.c"
		;;
	minix-3.3.0-sys-ai-self-migration.patch)
		grep -Fq 'AI_PIN_SELF handoff is completed by switch_to_user()' \
			"$MINIX_SRC/minix/kernel/system/do_ai.c" &&
		{ grep -Fq 'p->p_cpu != cpuid' \
			"$MINIX_SRC/minix/kernel/proc.c" ||
		  grep -Fq 'p->p_cpu_pending >= 0' \
			"$MINIX_SRC/minix/kernel/proc.c"; } &&
		grep -Fq 'goto not_runnable_pick_new;' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-sys-ai-self-migration-trace.patch)
		grep -Fq 'SYS_AI_PIN: endpoint=%d from=%u to=%d cpu=%u' \
			"$MINIX_SRC/minix/kernel/system/do_ai.c" &&
		grep -Fq 'SYS_AI_SWITCH: cpu=%u endpoint=%d target=%d flags=%x' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		grep -Fq 'SYS_AI_PIN: idle CPU %u received schedule IPI' \
			"$MINIX_SRC/minix/kernel/smp.c"
		;;
	minix-3.3.0-sys-ai-self-migration-preempt.patch)
		grep -Fq 'p->p_rts_flags &= ~RTS_PREEMPTED;' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
			{ grep -Fq 'if (was_preempted && p->p_cpu_time_left)' \
				"$MINIX_SRC/minix/kernel/proc.c" ||
			  grep -Fq 'requeue_at_head' \
				"$MINIX_SRC/minix/kernel/proc.c" ||
			  grep -Fq 'p->p_cpu_pending >= 0' \
				"$MINIX_SRC/minix/kernel/proc.c"; }
		;;
	minix-3.3.0-sys-ai-fpu-migration.patch)
		grep -Fq 'get_cpulocal_var(fpu_owner) == p' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		grep -Fq 'save_local_fpu(p, FALSE /*retain*/);' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		grep -Fq 'release_fpu(p);' "$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-sys-ai-single-wakeup.patch)
		grep -Fq 'SCHED_IPI_RESCHEDULE' \
			"$MINIX_SRC/minix/kernel/smp.c" &&
		grep -Fq 'smp_schedule_reschedule_sync(p)' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		{ grep -Fq 'target_was_idle = get_cpu_var' \
			"$MINIX_SRC/minix/kernel/proc.c" ||
		  grep -Fq 'p->p_cpu_pending >= 0' \
			"$MINIX_SRC/minix/kernel/proc.c"; }
		;;
	minix-3.3.0-sys-ai-deferred-handoff.patch)
		grep -Fq 'p->p_cpu_pending >= 0' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		grep -Fq 'caller->p_cpu_pending = cpu' \
			"$MINIX_SRC/minix/kernel/system/do_ai.c" &&
		grep -Fq 'int p_cpu_pending;' \
			"$MINIX_SRC/minix/kernel/proc.h"
		;;
	minix-3.3.0-sys-ai-service.patch)
		grep -Fq '{ "AI",' \
			"$MINIX_SRC/minix/commands/service/parse.c" &&
		grep -Fq 'SYS_AI }' \
			"$MINIX_SRC/minix/commands/service/parse.c"
		;;
	minix-3.3.0-xsave-avx.patch)
		grep -Fq 'FPU_XSAVE_SIZE' \
			"$MINIX_SRC/minix/include/arch/i386/include/fpu.h" &&
		grep -Fq 'xsave (%0)' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_system.c" &&
		grep -Fq 'fpu_avx_enabled()' \
			"$MINIX_SRC/minix/kernel/system/do_ai.c"
		;;
	minix-3.3.0-pae-i386.patch)
		grep -Fq 'vm_map_phys64' \
			"$MINIX_SRC/minix/include/minix/vm.h" &&
		grep -Fq 'read_cr4() & I386_CR4_PAE' \
			"$MINIX_SRC/minix/kernel/system/do_ai.c"
		;;
	minix-3.3.0-pae-vm-mapphys-width.patch)
		grep -Fq 'startaddr = m->m_lsys_vm_map_phys.phaddr;' \
			"$MINIX_SRC/minix/servers/vm/mmap.c" &&
		grep -Fq '0x%llx by %d' \
			"$MINIX_SRC/minix/servers/vm/mmap.c"
		;;
	minix-3.3.0-pae-fb-vbe-bar-fallback.patch)
		grep -Fq 'framebuffer_find_pci_bar' \
			"$MINIX_SRC/minix/drivers/video/fb/arch/i386/fb_arch.c" &&
		grep -Fq 'vm_map_phys64(SELF, (phys_bytes)map_start' \
			"$MINIX_SRC/minix/drivers/video/fb/arch/i386/fb_arch.c" &&
		grep -Fq 'VBE PhysBasePtr' \
			"$MINIX_SRC/minix/drivers/video/fb/arch/i386/fb_arch.c"
		;;
	minix-3.3.0-pae-fb-pci-acl.patch)
		grep -Fq 'SYSTEM pm rs ds vm vfs cat24c256 tda19988 pci' \
			"$MINIX_SRC/etc/system.conf" &&
		grep -Fq '3/0' \
			"$MINIX_SRC/etc/system.conf" &&
		grep -Fq '0/1' \
			"$MINIX_SRC/etc/system.conf"
		;;
	minix-3.3.0-pae-vm-region-end.patch)
		grep -Fq 'offset - r->vaddr < r->length' \
			"$MINIX_SRC/minix/servers/vm/region.c"
		;;
	minix-3.3.0-pae-vbe-probe.patch)
		grep -Fq 'pae_probe_kernel_update("PG SETUP")' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c" &&
		grep -Fq 'pae_probe_vm_update(PAE_PROBE_VM_STACK_MAP_FAIL' \
			"$MINIX_SRC/minix/servers/vm/main.c" &&
		grep -Fq '_MINIX_PAE_PROBE_H' \
			"$MINIX_SRC/minix/include/minix/pae_probe.h"
		;;
	minix-3.3.0-pae-probe-silent-init-trace.patch)
		grep -Fq '#define GIROTRON_PAE_PROBE_DISPLAY 0' \
			"$MINIX_SRC/minix/include/minix/pae_probe.h" &&
		grep -Fq 'PAE_PROBE_VM_INIT_BOOT_PROCS' \
			"$MINIX_SRC/minix/include/minix/pae_probe_status.h" &&
		grep -Fq 'PAE_PROBE_VM_INIT_GET_KINFO' \
			"$MINIX_SRC/minix/servers/vm/main.c"
		;;
	minix-3.3.0-pae-probe-silent-stub.patch)
		grep -Fq '(void)pixels;' \
			"$MINIX_SRC/minix/include/minix/pae_probe.h"
		;;
	minix-3.3.0-pae-probe-cr3-debug.patch)
		grep -Fq 'pae_probe_kernel_update_cr3' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c" &&
		{ grep -Fq 'pixels = (volatile uint32_t *)(uintptr_t)video_mem' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c" ||
		  grep -Fq 'pae_probe_framebuffer_mem != NULL' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c"; } &&
		grep -Fq 'k_percpu_stacks[0]' \
			"$MINIX_SRC/minix/kernel/arch/i386/arch_do_vmctl.c"
		;;
	minix-3.3.0-pae-framebuffer-map.patch)
		grep -Fq 'framebuffer_mapping_index = freeidx++' \
			"$MINIX_SRC/minix/kernel/arch/i386/memory.c" &&
		grep -Fq 'VMMF_UNCACHED | VMMF_WRITE' \
			"$MINIX_SRC/minix/kernel/arch/i386/memory.c" &&
		grep -Fq 'pae_probe_framebuffer_mem != NULL' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c" &&
		grep -Fq 'pae_probe_kernel_paging_active = 1' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c"
		;;
	minix-3.3.0-pae-probe-serial.patch)
		grep -Fq 'PAE K: %s CR4=' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c" &&
		grep -Fq 'PAE VM: st=' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c" &&
		grep -Fq 'PAE K: VM CR3=' \
			"$MINIX_SRC/minix/kernel/arch/i386/pg_utils.c"
		;;
	minix-3.3.0-pae-vm-alloc-diagnostic.patch)
		grep -Fq 'anon_pagefault: out of memory flags=' \
			"$MINIX_SRC/minix/servers/vm/mem_anon.c"
		;;
	minix-3.3.0-pae-vm-segv-context-diag.patch)
		grep -Fq 'VM: PAE_SIGSEGV_RO endpoint=' \
			"$MINIX_SRC/minix/servers/vm/pagefaults.c" &&
		grep -Fq 'VM: PAE_SIGSEGV_UNHANDLED endpoint=' \
			"$MINIX_SRC/minix/servers/vm/pagefaults.c"
		;;
	minix-3.3.0-pae-vm-pagefault-probe.patch)
		grep -Fq 'PAE_PROBE_VM_PF_INVALID' \
			"$MINIX_SRC/minix/include/minix/pae_probe_status.h" &&
		grep -Fq 'pae_probe_vm_update(PAE_PROBE_VM_PF_UNHANDLED' \
			"$MINIX_SRC/minix/servers/vm/pagefaults.c"
		;;
	minix-3.3.0-pae-exception-sigsegv-diag.patch)
		grep -Fq 'PAE exception: process=' \
			"$MINIX_SRC/minix/kernel/arch/i386/exception.c"
		;;
	minix-3.3.0-pae-exception-signal-delivery-fix.patch)
		grep -Fq 'cause_sig(proc_nr(saved_proc), ep->signum);' \
			"$MINIX_SRC/minix/kernel/arch/i386/exception.c"
		;;
	minix-3.3.0-pae-pagefault-context-diag.patch)
		grep -Fq 'PAE PFCTX: process=' \
			"$MINIX_SRC/minix/kernel/arch/i386/exception.c"
		;;
	minix-3.3.0-pae-pagefault-context-debugcon.patch)
		grep -Fq 'pae_pfctx_debugcon_puts' \
			"$MINIX_SRC/minix/kernel/arch/i386/exception.c" &&
		grep -Fq 'outb(0xe9' \
			"$MINIX_SRC/minix/kernel/arch/i386/exception.c"
		;;
	minix-3.3.0-pae-kinfo-abi.patch)
		grep -Fq 'unsigned int            mem_high_phys;' \
			"$MINIX_SRC/minix/include/minix/param.h"
		;;
	minix-3.3.0-pae-signal-source-diag.patch)
		grep -Fq 'PAE cause_sig: source=' \
			"$MINIX_SRC/minix/kernel/system.c"
		;;
	minix-3.3.0-pae-rs-endpoint-diag.patch)
		grep -Fq 'GIROTRON: RS endpoint invalid caller=' \
			"$MINIX_SRC/minix/kernel/proc.c" ||
		grep -Fq 'PAE sys_call invalid endpoint caller=' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-pae-rs-endpoint-debugcon.patch)
		grep -Fq 'pae_rs_endpoint_debugcon_puts' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		grep -Fq 'outb(0xe9' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-pae-rs-endpoint-state.patch)
		grep -Fq 'PAE mini_send RTS_NO_ENDPOINT:' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-pae-rs-receive-state.patch)
		grep -Fq 'PAE mini_receive RTS_NO_ENDPOINT:' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-pae-rs-exit-debugcon.patch)
		grep -Fq 'pae_rs_exit_diag_puts' \
			"$MINIX_SRC/minix/kernel/system.c" &&
		grep -Fq 'outb(0xe9' \
			"$MINIX_SRC/minix/kernel/system.c"
		;;
	minix-3.3.0-pae-ipc-dead-destination-diag.patch)
		grep -Fq 'PAE sys_call invalid endpoint caller=' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		grep -Fq 'PAE mini_receive RTS_NO_ENDPOINT:' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		grep -Fq 'PAE IPC EXIT endpoint=0x' \
			"$MINIX_SRC/minix/kernel/system.c"
		;;
	minix-3.3.0-pae-rs-up-stage-trace.patch)
		grep -Fq 'PAE RS_UP_RESULT: source=' \
			"$MINIX_SRC/minix/servers/rs/main.c" &&
		grep -Fq 'PAE RS_UP_STAGE: start_service=' \
			"$MINIX_SRC/minix/servers/rs/request.c"
		;;
	minix-3.3.0-pae-rs-debugcon-io.patch)
		grep -Fq 'io	e9;' "$MINIX_SRC/etc/system.conf"
		;;
	minix-3.3.0-pae-rs-up-debugcon.patch)
		grep -Fq 'PAE RS_UP_STAGE: %s=%d' \
			"$MINIX_SRC/minix/servers/rs/request.c"
		;;
	minix-3.3.0-input-init-trace.patch)
		grep -Fq 'INPUT_INIT before_ds_subscribe' \
			"$MINIX_SRC/minix/servers/input/input.c" &&
		grep -Fq 'INPUT_INIT after_tty_input_up' \
			"$MINIX_SRC/minix/servers/input/input.c"
		;;
	minix-3.3.0-input-main-trace.patch)
		grep -Fq 'INPUT_MAIN begin' \
			"$MINIX_SRC/minix/servers/input/input.c" &&
		grep -Fq 'INPUT_STARTUP after_sef_startup' \
			"$MINIX_SRC/minix/servers/input/input.c"
		;;
	minix-3.3.0-usbd-restart-init.patch)
		grep -Fq 'Restarting; reinitializing HCD and devman' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c"
		;;
	minix-3.3.0-pae-rs-up-label-debugcon.patch)
		grep -Fq 'PAE RS_UP_SERVICE: %s' \
			"$MINIX_SRC/minix/servers/rs/request.c"
		;;
	minix-3.3.0-pae-acpi-startup-debugcon.patch)
		grep -Fq 'ACPI_TRACE: pci_scan_begin' \
			"$MINIX_SRC/minix/drivers/power/acpi/acpi.c" &&
		grep -Fq 'ACPI_TRACE: sef_init_done' \
			"$MINIX_SRC/minix/drivers/power/acpi/acpi.c"
		;;
	minix-3.3.0-pae-acpi-map-failed-guard.patch)
		grep -Fq 'if (vir == (void *) -1)' \
			"$MINIX_SRC/minix/drivers/power/acpi/osminixxf.c" &&
		grep -Fq 'vm_map_phys failed at 0x%08x' \
			"$MINIX_SRC/minix/drivers/power/acpi/osminixxf.c"
		;;
	minix-3.3.0-pae-acpi-map-failed-sentinel.patch)
		! grep -Fq 'if (vir == MAP_FAILED)' \
			"$MINIX_SRC/minix/drivers/power/acpi/osminixxf.c" &&
		grep -Fq 'if (vir == (void *) -1)' \
			"$MINIX_SRC/minix/drivers/power/acpi/osminixxf.c"
		;;
	minix-3.3.0-pae-rs-up-reply-debugcon.patch)
		grep -Fq 'rs_up_debugcon("handler_return", result)' \
			"$MINIX_SRC/minix/servers/rs/main.c" &&
		grep -Fq 'rs_up_debugcon("reply_done", result)' \
			"$MINIX_SRC/minix/servers/rs/main.c"
		;;
	minix-3.3.0-pae-rs-start-service-debugcon.patch)
		grep -Fq 'rs_up_debugcon("create_service", r)' \
			"$MINIX_SRC/minix/servers/rs/manager.c" &&
		grep -Fq 'rs_up_debugcon("publish_service", r)' \
			"$MINIX_SRC/minix/servers/rs/manager.c" &&
		grep -Fq 'rs_up_debugcon("run_service", r)' \
			"$MINIX_SRC/minix/servers/rs/manager.c" &&
		grep -Fq 'void rs_up_debugcon(const char *stage, int result);' \
			"$MINIX_SRC/minix/servers/rs/proto.h"
		;;
	minix-3.3.0-pae-rs-publish-service-debugcon.patch)
		grep -Fq 'rs_up_debugcon("publish_ds_label", r)' \
			"$MINIX_SRC/minix/servers/rs/manager.c" &&
		grep -Fq 'rs_up_debugcon("publish_mapdriver", r)' \
			"$MINIX_SRC/minix/servers/rs/manager.c" &&
		grep -Fq 'rs_up_debugcon("publish_pci_set_acl", r)' \
			"$MINIX_SRC/minix/servers/rs/manager.c" &&
		grep -Fq 'rs_up_debugcon("publish_devman_bind_result", m.DEVMAN_RESULT)' \
			"$MINIX_SRC/minix/servers/rs/manager.c"
		;;
	minix-3.3.0-pae-vm-click-index.patch)
		grep -Fq 'static phys_clicks alloc_pages(int pages, int flags)' \
			"$MINIX_SRC/minix/servers/vm/alloc.c" &&
		grep -Fq 'phys_clicks mem = NO_MEM, i;' \
			"$MINIX_SRC/minix/servers/vm/alloc.c"
		;;
	minix-3.3.0-pae-vm-scattered-phys.patch)
		grep -Fq 'phys_bytes pt_dir_pages[I386_PAE_PDPT_ENTRIES + 1];' \
			"$MINIX_SRC/minix/servers/vm/pt.h" &&
		grep -Fq 'pt->pt_dir_pages[pde + 1]' \
			"$MINIX_SRC/minix/servers/vm/pagetable.c" &&
		! grep -Fq 'spare PAE block is not contiguous' \
			"$MINIX_SRC/minix/servers/vm/pagetable.c"
		;;
	minix-3.3.0-vfs-worker-lost-wakeup.patch)
		grep -Fq 'static void worker_sleep(int wait_for_work)' \
			"$MINIX_SRC/minix/servers/vfs/worker.c" &&
		grep -Fq 'while (wait_for_work && worker->w_fp == NULL)' \
			"$MINIX_SRC/minix/servers/vfs/worker.c" &&
		grep -Fq 'worker_sleep(TRUE);' \
			"$MINIX_SRC/minix/servers/vfs/worker.c" &&
		grep -Fq 'worker_sleep(FALSE);' \
			"$MINIX_SRC/minix/servers/vfs/worker.c"
		;;
	minix-3.3.0-pae-memory-map.patch)
		grep -Fq 'vm_map_phys64(SELF, pagestart, PAGE_SIZE)' \
			"$MINIX_SRC/minix/drivers/storage/memory/memory.c"
		;;
	minix-3.3.0-pae-tty-phys-address.patch)
		grep -Fq 'vm_map_phys64(user_endpt,' \
			"$MINIX_SRC/minix/drivers/tty/tty/arch/i386/console.c" &&
		grep -Fq 'vm_map_phys64(SELF, vid_base, vid_size)' \
			"$MINIX_SRC/minix/drivers/tty/tty/arch/i386/console.c" &&
		grep -Fq 'vm_map_phys64(SELF, GA_VIDEO_ADDRESS, GA_FONT_SIZE)' \
			"$MINIX_SRC/minix/drivers/tty/tty/arch/i386/console.c"
		;;
	minix-3.3.0-ddekit-pae-phys.patch)
		grep -Fq 'typedef uint64_t           ddekit_phys_addr_t;' \
			"$MINIX_SRC/minix/include/ddekit/types.h" &&
		grep -Fq 'ddekit_phys_addr_t phy_start;' \
			"$MINIX_SRC/minix/lib/libddekit/src/pgtab.c" &&
		grep -Fq 'ddekit_phys_addr_t ddekit_pgtab_get_physaddr' \
			"$MINIX_SRC/minix/lib/libddekit/src/pgtab.c"
		;;
	minix-3.3.0-pm-exit-trace.patch)
		grep -Fq 'PM_EXIT_TRACE exit_proc begin' \
			"$MINIX_SRC/minix/servers/pm/forkexit.c" ||
		grep -Fq 'pm_exit_trace("exit_proc begin"' \
			"$MINIX_SRC/minix/servers/pm/forkexit.c"
		;;
	minix-3.3.0-pm-exit-trace-diagctl.patch)
		grep -Fq 'sys_diagctl(DIAGCTL_CODE_DIAG, line, length)' \
			"$MINIX_SRC/minix/servers/pm/forkexit.c"
		;;
	minix-3.3.0-girotron.patch)
		grep -Fq 'service girotron_hdc' "$MINIX_SRC/etc/system.conf" &&
		grep -Fq 'SUBDIR+= girotron' "$MINIX_SRC/minix/commands/Makefile" &&
		grep -Fq 'SUBDIR+= girotron' "$MINIX_SRC/minix/servers/Makefile" &&
		grep -Fq 'INCS+=	girotron_hdc.h girotron_ipc.h' \
			"$MINIX_SRC/minix/include/minix/Makefile" &&
		grep -Fq './service/girotron_hdc' \
			"$MINIX_SRC/distrib/sets/lists/minix/mi"
		;;
	minix-3.3.0-girotron-raw-headers.patch)
		grep -Fq 'girotron_hdc_raw.h girotron_hdc_region.h' \
			"$MINIX_SRC/minix/include/minix/Makefile" &&
		grep -Fq './usr/include/minix/girotron_hdc_region.h' \
			"$MINIX_SRC/distrib/sets/lists/minix/mi"
		;;
	minix-3.3.0-girotron-vbe-handoff.patch)
		test -f "$MINIX_SRC/minix/drivers/video/fb/arch/i386/fb_arch.c" &&
		grep -q GET_KINFO_FRAMEBUFFER "$MINIX_SRC/minix/include/minix/com.h"
		;;
	minix-3.3.0-vbe-rgb565.patch)
		grep -Fq 'info->mfi_depth == 16' \
			"$MINIX_SRC/minix/drivers/video/fb/arch/i386/fb_arch.c" &&
		grep -Fq 'fbvs.bits_per_pixel != 16 &&' \
			"$MINIX_SRC/minix/drivers/video/fb/fb.c" &&
		grep -Fq 'if (bytespp == 2)' \
			"$MINIX_SRC/minix/drivers/video/fb/fb.c"
		;;
	minix-3.3.0-girotron-vbe-deferred.patch)
		grep -Fq 'Keep the BIOS text console visible while the kernel and boot modules' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c" &&
		! grep -Fq 'Configure VBE before handing control' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c"
		;;
	minix-3.3.0-girotron-vga-console.patch)
		grep -Fq 'menu=1 - GiroTron Desktop (VBE;' \
			"$MINIX_SRC/releasetools/release.functions" &&
		grep -Fq 'menu=2 - USB experimental (xHCI;' \
			"$MINIX_SRC/releasetools/release.functions" &&
		grep -Fq 'girotron_usb_experimental=yes' \
			"$MINIX_SRC/releasetools/release.functions" &&
		grep -Fq 'menu=3 - Shell MINIX (login;' \
			"$MINIX_SRC/releasetools/release.functions" &&
		grep -Fq 'menu=4 - GiroTron Desktop reduzido (VBE 800x600x16;' \
			"$MINIX_SRC/releasetools/release.functions" &&
		if [ "${GIROTRON_IMGRD_DIAGNOSTICS:-0}" = "1" ]; then
			grep -Fq 'menu=5 - Diagnostico imgrd (VGA;' \
				"$MINIX_SRC/releasetools/release.functions" &&
			test "$(grep -c '^menu=' \
				"$MINIX_SRC/releasetools/release.functions")" -eq 5
		else
			test "$(grep -c '^menu=' \
				"$MINIX_SRC/releasetools/release.functions")" -eq 4
		fi
		;;
	minix-3.3.0-pckbd-mouse-enable.patch)
		grep -q 'Enable mouse data reporting' \
			"$MINIX_SRC/minix/drivers/hid/pckbd/pckbd.c"
		;;
	minix-3.3.0-pckbd-io-error-guards.patch)
		awk '
			/^kb_wait\(void\)/ { in_wait = 1 }
			in_wait && /PCKBD: wait sys_inb\(\) failed:/ {
				if (getline > 0 && /return FALSE;/) found = 1
			}
			in_wait && /^}/ { exit(found ? 0 : 1) }
			END { if (!found) exit 1 }
		' "$MINIX_SRC/minix/drivers/hid/pckbd/pckbd.c" &&
		awk '
			/^kbc_read\(void\)/ { in_read = 1 }
			in_read && /PCKBD: read sys_inb\(\) failed \(1\):/ {
				if (getline > 0 && /continue;/) found = 1
			}
			in_read && /^}/ { exit(found ? 0 : 1) }
			END { if (!found) exit 1 }
		' "$MINIX_SRC/minix/drivers/hid/pckbd/pckbd.c"
		;;
	minix-3.3.0-pci-acl-error-propagation.patch)
		! grep -Fq 'panic("pci_set_acl:' \
			"$MINIX_SRC/minix/lib/libsys/pci_set_acl.c" &&
		! grep -Fq 'panic("pci_del_acl:' \
			"$MINIX_SRC/minix/lib/libsys/pci_del_acl.c" &&
		grep -Fq 'return r;' "$MINIX_SRC/minix/lib/libsys/pci_set_acl.c" &&
		grep -Fq 'return r;' "$MINIX_SRC/minix/lib/libsys/pci_del_acl.c"
		;;
	minix-3.3.0-pci-sys-getmachine-diagnostic.patch)
		grep -Fq 'PCI: sys_getmachine failed:' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c"
		;;
	minix-3.3.0-pci-sys-getmachine-error-propagation.patch)
		awk '
			/PCI: sys_getmachine failed:/ { checking = 1 }
			checking && /return r;/ { found = 1 }
			checking && index($0, "if (machine.apic_enabled") {
				exit(found ? 0 : 1)
			}
			END { if (!found) exit 1 }
		' "$MINIX_SRC/minix/drivers/bus/pci/pci.c"
		;;
	minix-3.3.0-pci-init-stage-trace.patch)
		grep -Fq 'pci_init_trace("callback_entered", OK);' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c" &&
		grep -Fq 'pci_init_trace("sys_getmachine", r);' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c" &&
		grep -Fq 'pci_init_trace("init_complete", OK);' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c"
		;;
	minix-3.3.0-pci-init-progress-trace.patch)
		grep -Fq 'pci_init_trace("pci_intel_init_entered", OK);' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c" &&
		grep -Fq 'pci_init_trace("acpi_get_irq_begin", bus);' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c" &&
		grep -Fq 'pci_init_trace("acpi_get_irq_complete", irq);' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c"
		;;
	minix-3.3.0-pci-init-progress-trace-fix.patch)
		awk '
			/^[[:space:]]*pci_init_trace\("pci_intel_init_entered", OK\);/ {
				in_init = 1
			}
			in_init && /^[[:space:]]*u16_t vid, did;/ { vid_decl = NR }
			in_init && /^[[:space:]]*int s, i, r, busind, busnr;/ { status_decl = NR }
			in_init && /^[[:space:]]*pci_init_trace\("pci_config_probe_begin", OK\);/ { probe = NR }
			in_init && /^[[:space:]]*pci_init_trace\("pci_config_vendor_read", vid\);/ { vendor = NR }
			in_init && /^[[:space:]]*pci_init_trace\("pci_config_device_read", did\);/ { device = NR }
			in_init && /^[[:space:]]*pci_init_trace\("pci_config_clear_begin", OK\);/ { clear_begin = NR }
			in_init && /^[[:space:]]*pci_init_trace\("pci_config_clear_result", s\);/ { clear_result = NR }
			in_init && /pci_init_trace\("pci_bus_scan_begin", busind\);/ { in_init = 0 }
			END {
				if (!(vid_decl && status_decl && probe &&
				    vid_decl < probe && status_decl < probe &&
				    probe < vendor && vendor < device &&
				    device < clear_begin && clear_begin < clear_result))
					exit 1
			}
		' "$MINIX_SRC/minix/drivers/bus/pci/pci.c"
		;;
	minix-3.3.0-pci-acpi-endpoint-trace.patch)
		grep -Fq 'pci_init_trace("acpi_endpoint_lookup_begin", OK);' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c" &&
		grep -Fq 'pci_init_trace("acpi_endpoint_lookup_result", r);' \
			"$MINIX_SRC/minix/drivers/bus/pci/pci.c"
		;;
	minix-3.3.0-pci-init-trace-libc.patch)
		grep -Fq 'LDADD+=	-lsys -ltimers -lc' \
			"$MINIX_SRC/minix/drivers/bus/pci/Makefile"
		;;
	minix-3.3.0-usbd-root-ports.patch)
		grep -q HCD_MAX_ROOT_PORTS \
			"$MINIX_SRC/minix/drivers/usb/usbd/include/usbd/hcd_interface.h"
		;;
	minix-3.3.0-uhci-control-completion.patch)
		grep -Fq 'uhci_token_transfer' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/uhci/uhci.c" &&
		grep -Fq 'UHCI_FRAME_QH_FLAG' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/uhci/uhci.c" &&
		grep -Fq 'HCD: control len zero' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c" &&
		grep -Fq 'control_wlength' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/uhci/uhci.c"
		;;
	minix-3.3.0-usbd-event-guard.patch)
		grep -Fq 'hcd_lock * event_guard;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/include/usbd/hcd_common.h" &&
		grep -Fq 'device->pending_event_valid' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd_common.c" &&
		grep -Fq 'HCD_NO_CLKCONF' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd_common.c"
		;;
	minix-3.3.0-usbd-scheduler-init-order.patch)
		awk '
			/usbd_init_scheduler\(void\)/ { in_init = 1 }
			in_init && /urb_lock = ddekit_sem_init\(0\);/ {
				urb_lock_line = NR
			}
			in_init && /handled_lock = ddekit_sem_init\(0\);/ {
				handled_lock_line = NR
			}
			in_init && /urb_thread = ddekit_thread_create/ {
				thread_line = NR
			}
			in_init && /return EXIT_SUCCESS;/ {
				exit(urb_lock_line < handled_lock_line &&
					handled_lock_line < thread_line ? 0 : 1)
			}
			END {
				if (!(urb_lock_line < handled_lock_line &&
						handled_lock_line < thread_line))
					exit 1
			}
		' "$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd_schedule.c"
		;;
	minix-3.3.0-xhci-multi-device.patch)
		grep -Fq 'hcd_device_state * active_device;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/include/usbd/hcd_interface.h" &&
		grep -Fq 'this_device->driver->device_lock' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c" &&
		grep -Fq 'controller->slots[controller->active_slot].address = value;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		! grep -Fq 'claimed_port' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-xhci-phase0-guard.patch)
		grep -Fq 'xHCI: control submission rejected: no active slot' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'xHCI: device mapping failed' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'hcd_device_finish(this_device, "USB device enumeration failed");' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c" &&
		grep -Fq 'return;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c"
		;;
	minix-3.3.0-xhci-transfer-event-trace.patch)
		grep -Fq 'xHCI: control submit slot' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'xHCI: transfer timeout slot' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		{ grep -Fq 'xHCI: ignored transfer event' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" ||
		  grep -Fq 'xHCI: out-of-turn transfer event' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"; }
		;;
	minix-3.3.0-xhci-event-lock.patch)
		grep -Fq 'ddekit_sem_down(controller->event_lock);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'xHCI: failed to initialize event lock' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'ddekit_sem_deinit(xhci.event_lock);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-hcd-interrupt-interval.patch)
		grep -Fq 'if (urb->type == HCD_TRANSFER_INTERRUPT)' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c" &&
		grep -Fq 'request.interval = urb->interval;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c"
		;;
	minix-3.3.0-xhci-interrupt-interval.patch)
		grep -Fq '#define XHCI_EP_INTERVAL_SHIFT' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'input_endpoint[0] = interval << XHCI_EP_INTERVAL_SHIFT;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'request->speed == HCD_SPEED_HIGH' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-i386.patch)
		grep -Fq '.elif ${MACHINE_ARCH} == "i386"' \
			"$MINIX_SRC/minix/drivers/usb/Makefile"
		;;
	minix-3.3.0-usbd-i386-config.patch)
		grep -Fq 'SUBDIR= .WAIT base/i386' \
			"$MINIX_SRC/minix/drivers/usb/usbd/Makefile" &&
		grep -Fq '0c/03/30 # PCI xHCI host controller' \
			"$MINIX_SRC/minix/drivers/usb/usbd/usbd.conf" &&
		cmp -s "$PROJECT_DIR/minix/drivers/usb/usbd/base/i386/Makefile" \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/i386/Makefile" &&
		cmp -s "$PROJECT_DIR/minix/drivers/usb/usbd/base/i386/usbd_i386.c" \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/i386/usbd_i386.c" &&
		grep -Fq 'event polling active' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'hcd_device_state *transfer_device;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'xhci.driver.device_lock = xhci.device_lock;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-startup-trace.patch)
		grep -Fq 'usbd_trace("after ddekit_init")' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c"
		;;
	minix-3.3.0-usbd-enable-serial-trace.patch)
		grep -Fq 'static const char prefix[] = "USBD-TRACE: "' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" &&
		grep -Fq 'write(fd, stage, length)' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" ||
		grep -Fq 'printf("USBD-TRACE: %s\n", stage);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" ||
		grep -Fq 'write(fd, stage, strlen(stage))' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" ||
		grep -Fq 'usbd_diag_append(prefix, stage);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c"
		;;
	minix-3.3.0-usbd-active-trace.patch)
		grep -Fq 'USBD_ACTIVE: HCD, devman, USB server and URB scheduler initialized' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c"
		;;
	minix-3.3.0-usbd-trace-stdio.patch)
		# O rasto do usbd ja existe na forma final e mais segura: SO ficheiro
		# (painel/sonda), sem escrita nenhuma no terminal. Foi esta a correcao
		# que substituiu o printf + open() que o patch introduzia (sonda do
		# HP, 27-11-2026: o usbd ficava preso dentro do proprio rasto).
		# Ver PROCEDIMENTO-GERAL.md §1 R1/R2 (F1/F2 no registo).
		# Qualquer das marcas conta como "ja aplicado".
		grep -Fq 'usbd_diag_append(prefix, stage);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" ||
		grep -Fq 'usbd_diag_tty_write(prefix, stage);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" ||
		{ grep -Fq 'printf("%s%s\n", prefix, stage);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" &&
		  { grep -Fq 'fd = open("/dev/tty00", O_WRONLY);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" ||
		    grep -Fq 'USBD_DIAG_TTY' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c"; }; }
		;;
	minix-3.3.0-usb-register-ep-perm-trace.patch)
		grep -Fq 'USB_REGISTER_DRIVER: endpoint=%d result=%d' \
			"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c" &&
		grep -Fq 'result=%d (EPERM)' \
			"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c"
		;;
	minix-3.3.0-usb-async-driver-announce.patch)
		grep -Fq 'result = asynsend3(ep, msg, AMF_NOREPLY);' \
			"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c" &&
		grep -Fq 'USB_ANNOUCE_DEV: endpoint=%d result=%d' \
			"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c"
		;;
	minix-3.3.0-ddekit-usb-queue-before-init.patch)
		grep -Fq 'static void _ddekit_usb_thread(struct ddekit_minix_msg_q *mq)' \
			"$MINIX_SRC/minix/lib/libddekit/src/usb_client.c" &&
		usb_queue_registered_before_init
		;;
		minix-3.3.0-ddekit-usb-input-queue-range.patch)
			grep -Fq 'USB_BASE + 0xff);' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_client.c" &&
			! grep -Fq 'USB_BASE + 0x1000);' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_client.c"
			;;
		minix-3.3.0-ddekit-usb-device-connect-serialization.patch)
			grep -Fq 'static ddekit_lock_t device_connect_lock;' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c" &&
			grep -Fq 'ddekit_lock_lock(&device_connect_lock);' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c" &&
			grep -Fq 'USB_DEVICE_CONNECT: id=%d interfaces=0x%x result=%d' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c"
			;;
		minix-3.3.0-usb-dispatch-trace.patch)
			grep -Fq 'USBD-DISPATCH: ' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c" &&
			grep -Fq 'usbd_dispatch_trace("register ep=%d dev_id=%d' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c"
			;;
		minix-3.3.0-devmand-dispatch-trace.patch)
			grep -Fq 'DEVMAND-TRACE: ' \
				"$MINIX_SRC/minix/commands/devmand/main.c" &&
			grep -Fq 'devmand_trace("launched label=%s major=%d' \
				"$MINIX_SRC/minix/commands/devmand/main.c"
			;;
		minix-3.3.0-usb-hid-dispatch-fix.patch)
			grep -Fq 'drv->urbs[i] != NULL' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c" &&
			grep -Fq 'mx_urb->dev_id >= MAX_DEVS ||' \
				"$MINIX_SRC/minix/lib/libddekit/src/usb_server.c"
			;;
		minix-3.3.0-devmand-match-specificity.patch)
			grep -Fq 'if (id->bDeviceClass != _id->bDeviceClass) return -1;' \
				"$MINIX_SRC/minix/commands/devmand/main.c" &&
			grep -Fq 'score = match_usb_id(mid, id);' \
				"$MINIX_SRC/minix/commands/devmand/main.c" &&
			grep -Fq 'if (score > best_score)' \
				"$MINIX_SRC/minix/commands/devmand/main.c"
			;;
	minix-3.3.0-ddekit-usb-input-queue-range.patch)
		grep -Fq 'USB_BASE + 0xff);' \
			"$MINIX_SRC/minix/lib/libddekit/src/usb_client.c" &&
		! grep -Fq 'USB_BASE + 0x1000);' \
			"$MINIX_SRC/minix/lib/libddekit/src/usb_client.c"
		;;
	minix-3.3.0-usbd-post-hcd-trace.patch)
		{ grep -Fq 'USBD-TRACE: before devman initialization' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" ||
		  grep -Fq 'usbd_trace("before devman initialization")' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c"; } &&
		{ grep -Fq 'USBD-TRACE: before USB server loop' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c" ||
		  grep -Fq 'usbd_trace("before USB server loop")' \
			"$MINIX_SRC/minix/drivers/usb/usbd/base/usbd.c"; }
		;;
	minix-3.3.0-usbd-xhci-port-trace.patch)
		grep -Fq 'DDEKit USB callbacks registered' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd_ddekit.c" &&
		grep -Fq 'xHCI root-port scan active' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-xhci-register-order.patch)
		grep -Fq 'xhci_write(controller, offset, (uint32_t)value);' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'controller_status & XHCI_STS_HOST_CONTROLLER_ERROR' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-xhci-enum-trace.patch)
		grep -Fq 'xHCI: control request %u type' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'xHCI: control transfer completion' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-enumeration-progress-trace-v2.patch)
		grep -Fq 'HCD: requesting configuration descriptors' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c" &&
		grep -Fq 'xHCI: control setup callback' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-set-address-trace.patch)
		grep -Fq 'HCD: SET_ADDRESS URB handled' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c" &&
		grep -Fq 'xHCI: endpoint event dispatched' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-control-wait-trace.patch)
		grep -Fq 'HCD: control endpoint event received' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/hcd.c"
		;;
	minix-3.3.0-usbd-xhci-endpoint-direct-dispatch.patch)
		grep -Fq 'device = controller->driver.active_device;' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'hcd_device_continue(device, HCD_EVENT_ENDPOINT,' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-xhci-endpoint-direct-dispatch.patch)
		grep -Fq 'hcd_device_continue(controller->active_device' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usbd-xhci-bulk-trace.patch)
		grep -Fq 'xHCI: submit bulk IN' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c" &&
		grep -Fq 'xHCI: bulk transfer completion failed' \
			"$MINIX_SRC/minix/drivers/usb/usbd/hcd/xhci/xhci.c"
		;;
	minix-3.3.0-usb-storage-diagnostic-output.patch)
		grep -Fq '#define MASS_TRACE(message)' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/common.h" &&
		grep -Fq 'bulk endpoint discovery failed' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-endpoint-trace.patch)
		grep -Fq 'configuration descriptor transfer failed' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'valid bulk endpoints not found' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-parser-diagnostic-trace.patch)
		grep -Fq 'unexpected configuration descriptor type' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'invalid descriptor length or buffer boundary' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-config-length.patch)
		grep -Fq 'invalid configuration descriptor total length' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'while (cur_byte < config_length)' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-capacity.patch)
		grep -Fq 'READ CAPACITY reports the last LBA' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq '((u64_t)llba + 1) * blen' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-safecopy-trace.patch)
		grep -Fq 'block write reached storage buffer copy' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'write data grant copy failed' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-block-transfer-trace.patch)
		grep -Fq 'block transfer callback entered' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'block transfer dispatching write' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-callback-rate-limit.patch)
		grep -Fq 'callback_trace_count < 8' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-read-progress-trace.patch)
		grep -Fq 'block read started' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-read-stage-trace.patch)
		grep -Fq 'block read before safecopyto' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'block read copy stage completed' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'block read completed' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-storage-multi-device.patch)
		grep -Eq '#define MAX_PERIPHS[[:space:]]+\(2\)' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.h" &&
		grep -Fq 'static mass_storage_state driver_state;' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'sel_drive < MAX_PERIPHS * MAX_DRIVES' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'USB storage peripheral slot %u connected' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-usb-console-trace-noop.patch)
		grep -Fq '#define MASS_TRACE(message) do { } while (0)' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/common.h"
		;;
	minix-3.3.0-mfs-block-safecopy-trace.patch)
		grep -Fq 'MFS: block special safecopy failed' \
			"$MINIX_SRC/minix/fs/mfs/read.c"
		;;
	minix-3.3.0-mfs-block-safecopy-serial-trace.patch)
		grep -Fq 'MFS: serial block safecopy trace' \
			"$MINIX_SRC/minix/fs/mfs/read.c" ||
		grep -Fq 'Do not call VFS while handling an MFS block request.' \
			"$MINIX_SRC/minix/fs/mfs/read.c"
		;;
	minix-3.3.0-mfs-bdev-request-trace.patch)
		grep -Fq 'MFS: block write request' \
			"$MINIX_SRC/minix/fs/mfs/read.c" ||
		grep -Fq 'Do not call VFS while handling an MFS block request.' \
			"$MINIX_SRC/minix/fs/mfs/read.c"
		;;
	minix-3.3.0-mfs-trace-no-vfs-reentry.patch)
		grep -Fq 'Do not call VFS while handling an MFS block request.' \
			"$MINIX_SRC/minix/fs/mfs/read.c" &&
		! grep -Fq 'access("/etc/girotron-usb-io-test"' \
			"$MINIX_SRC/minix/fs/mfs/read.c" &&
		! grep -Fq 'open("/dev/tty00"' \
			"$MINIX_SRC/minix/fs/mfs/read.c"
		;;
	minix-3.3.0-mfs-vfs-grant-error-context.patch)
		grep -Fq 'MFS_VFS_REQUEST: type=' \
			"$MINIX_SRC/minix/fs/mfs/main.c"
		;;
	minix-3.3.0-mfs-vfs-request-trace.patch)
		grep -Fq 'MFS_VFS_BEGIN: seq=' \
			"$MINIX_SRC/minix/fs/mfs/main.c" &&
		grep -Fq 'MFS_VFS_END: seq=' \
			"$MINIX_SRC/minix/fs/mfs/main.c"
		;;
	minix-3.3.0-imgrd-visible-iovec-diagnostic.patch)
		grep -Fq 'GIROTRON_IMGRD_DIAGNOSTICS' \
			"$MINIX_SRC/minix/lib/libblockdriver/Makefile" &&
		grep -Fq 'GIROTRON_IMGRD: request=' \
			"$MINIX_SRC/minix/lib/libblockdriver/driver.c"
		;;
	minix-3.3.0-imgrd-all-requests-console.patch)
		grep -Fq 'GIROTRON_IMGRD: begin request=' \
			"$MINIX_SRC/minix/lib/libblockdriver/driver.c" &&
		grep -Fq 'GIROTRON_IMGRD: end request=' \
			"$MINIX_SRC/minix/lib/libblockdriver/driver.c"
		;;
	minix-3.3.0-imgrd-iovec-einval-fallback.patch)
		grep -Fq 'individual read retry failed' \
			"$MINIX_SRC/minix/lib/libminixfs/cache.c" &&
		grep -Fq 'retry_bdev_gather(dev, pos, iovec' \
			"$MINIX_SRC/minix/lib/libminixfs/cache.c"
		;;
	minix-3.3.0-imgrd-iovec-validation-diagnostic.patch)
		grep -Fq 'vector validation=copy-failed' \
			"$MINIX_SRC/minix/lib/libblockdriver/driver.c" &&
		grep -Fq 'vector[%u] size=%lu' \
			"$MINIX_SRC/minix/lib/libblockdriver/driver.c"
		;;
	minix-3.3.0-usb-storage-config-length.patch)
		grep -Fq 'invalid configuration descriptor total length' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c" &&
		grep -Fq 'while (cur_byte < config_length)' \
			"$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.c"
		;;
	minix-3.3.0-devmand-usb-driver-start-check.patch)
		grep -Fq 'devmand: failed to start driver %s for %s ' \
			"$MINIX_SRC/minix/commands/devmand/main.c"
		;;
	minix-3.3.0-devmand-async-driver-start.patch)
		grep -Fq 'devmand: launched driver %s with label %s for device %d ' \
			"$MINIX_SRC/minix/commands/devmand/main.c" &&
		grep -Fq 'char label[DEVMAND_DRIVER_LABEL_LEN];' \
			"$MINIX_SRC/minix/commands/devmand/main.c" &&
		grep -Fq 'ret >= DEVMAND_DRIVER_LABEL_LEN' \
			"$MINIX_SRC/minix/commands/devmand/main.c" &&
		grep -Fq 'reap_service_commands();' \
			"$MINIX_SRC/minix/commands/devmand/main.c"
		;;
	minix-3.3.0-ddekit-pci-i386.patch)
		grep -q pci_dev_count "$MINIX_SRC/minix/lib/libddekit/src/pci.c" &&
		grep -q DDEKIT_PCI_RESOURCE_IO \
			"$MINIX_SRC/minix/include/ddekit/pci.h"
		;;
	minix-3.3.0-i386-generated-kernel-headers.patch)
		grep -q procoffsets.h \
			"$MINIX_SRC/minix/kernel/arch/i386/sconst.h"
		;;
	minix-3.3.0-usb-hub-port-cap.patch)
		grep -q 'USB_HUB_PORT_LIMIT 255' \
			"$MINIX_SRC/minix/drivers/usb/usb_hub/usb_hub.c"
		;;
	minix-3.3.0-usb-root-boot.patch)
		grep -q 'Waiting for USB root device' \
			"$MINIX_SRC/minix/drivers/storage/ramdisk/rc"
		;;
	minix-3.3.0-girotron-ramroot.patch)
		grep -Fq 'loadramdisk "$ramimagename" || exit 1' \
			"$MINIX_SRC/minix/drivers/storage/ramdisk/rc" &&
		grep -Fq 'RAMROOT_MFS' "$MINIX_SRC/releasetools/x86_hdimage.sh" &&
		grep -Fq 'IMGRD_IMAGE' \
			"$MINIX_SRC/minix/drivers/storage/memory/Makefile"
		;;
	minix-3.3.0-girotron-ramdisk-storage-deferred.patch)
		grep -Fq 'GiroTron RAM root: deferring PCI and storage startup' \
			"$MINIX_SRC/minix/drivers/storage/ramdisk/rc" &&
		! sed -n '/GiroTron RAM root: deferring PCI and storage startup/,$p' \
			"$MINIX_SRC/minix/drivers/storage/ramdisk/rc" |
			grep -Fq '/service/at_wini'
		;;
	minix-3.3.0-girotron-ramdisk-acpi-required.patch)
		grep -Fq 'if [ -e $ACPI ]' \
			"$MINIX_SRC/minix/drivers/storage/ramdisk/rc"
		;;
	minix-3.3.0-girotron-ramdisk-input-deferred.patch)
		! grep -Fq '/bin/service -c up /service/input -dev /dev/kbdmux' \
			"$MINIX_SRC/minix/drivers/storage/ramdisk/rc" &&
		! grep -Fq '/bin/service -c up /service/pckbd' \
			"$MINIX_SRC/minix/drivers/storage/ramdisk/rc"
		;;
	minix-3.3.0-girotron-ramroot-compress.patch)
		grep -Fq 'GIROTRON_IMGRD_COMPRESSED' \
			"$MINIX_SRC/minix/drivers/storage/memory/memory.c" &&
		grep -Fq 'uncompress(imgrd_uncompressed' \
			"$MINIX_SRC/minix/drivers/storage/memory/memory.c" &&
		grep -Fq -- '-lz' \
			"$MINIX_SRC/minix/drivers/storage/memory/Makefile"
		;;
	minix-3.3.0-girotron-ramroot-progress.patch)
		grep -Fq 'memory: imgrd inflate starts' \
			"$MINIX_SRC/minix/drivers/storage/memory/memory.c" &&
		grep -Fq 'memory: imgrd inflate finished' \
			"$MINIX_SRC/minix/drivers/storage/memory/memory.c"
		;;
	minix-3.3.0-girotron-ramroot-read-progress.patch)
		grep -Fq 'memory: imgrd read request' \
			"$MINIX_SRC/minix/drivers/storage/memory/memory.c"
		;;
	minix-3.3.0-girotron-ramroot-read-completion.patch)
		grep -Fq 'memory: imgrd safecopy returned' \
			"$MINIX_SRC/minix/drivers/storage/memory/memory.c"
		;;
	minix-3.3.0-girotron-ramroot-vfs-mount-progress.patch)
		grep -Fq 'VFS: starting initial imgrd mount' \
			"$MINIX_SRC/minix/servers/vfs/main.c" &&
		grep -Fq 'MFS: initial readsuper entered' \
			"$MINIX_SRC/minix/fs/mfs/mount.c"
		;;
	minix-3.3.0-girotron-init-progress.patch)
		grep -Fq 'init: main entered' "$MINIX_SRC/sbin/init/init.c" &&
		grep -Fq 'init: /etc/rc completed successfully' \
			"$MINIX_SRC/sbin/init/init.c"
		;;
	minix-3.3.0-girotron-init-noctty-debug.patch)
		grep -Fq 'open("/dev/tty00", O_WRONLY | O_NONBLOCK | O_NOCTTY)' \
			"$MINIX_SRC/sbin/init/init.c" &&
		grep -Fq 'open(_PATH_CONSOLE, O_WRONLY | O_NONBLOCK | O_NOCTTY)' \
			"$MINIX_SRC/sbin/init/init.c"
		;;
	minix-3.3.0-girotron-init-runcom-trace.patch)
		grep -Fq 'init: runcom fork begin' "$MINIX_SRC/sbin/init/init.c" &&
		grep -Fq 'init: setctty open begin' "$MINIX_SRC/sbin/init/init.c" &&
		grep -Fq 'init: setctty login_tty returned' \
			"$MINIX_SRC/sbin/init/init.c"
		;;
	minix-3.3.0-girotron-init-skip-dtr-delay-diag.patch)
		grep -Fq 'init: setctty delay bypassed' \
			"$MINIX_SRC/sbin/init/init.c"
		;;
	minix-3.3.0-girotron-init-runcom-exit-status-diag.patch)
		grep -Fq 'init: /etc/rc signal=%d wait=0x%x' \
			"$MINIX_SRC/sbin/init/init.c" &&
		grep -Fq 'init: /etc/rc wait=0x%x' \
			"$MINIX_SRC/sbin/init/init.c"
		;;
	minix-3.3.0-girotron-init-schedule.patch)
		grep -Fq 'GIROTRON: init privilege allowed' \
			"$MINIX_SRC/minix/kernel/system/do_privctl.c" &&
		grep -Fq 'GIROTRON: init selected by scheduler' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-girotron-init-ipc.patch)
		grep -Fq 'GIROTRON: init entered IPC call' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-girotron-init-ipc-completion.patch)
		grep -Fq 'GIROTRON: init IPC completed call' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-girotron-init-ipc-trace.patch)
		grep -Fq 'GIROTRON: init IPC enter #' \
			"$MINIX_SRC/minix/kernel/proc.c" &&
		grep -Fq 'GIROTRON: init IPC exit #' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-girotron-init-ipc-trace-expand.patch)
		grep -Fq 'girotron_init_ipc_count < 48' \
			"$MINIX_SRC/minix/kernel/proc.c"
		;;
	minix-3.3.0-girotron-boot-default.patch)
		grep -Fq 'banner=GIROTRON BUILD ID:' \
			"$MINIX_SRC/releasetools/release.functions" &&
		if [ "${USB_IO_TEST:-0}" = "1" ]; then
			grep -Fq 'default=2' "$MINIX_SRC/releasetools/release.functions"
		elif [ "${GIROTRON_IMGRD_DIAGNOSTICS:-0}" = "1" ]; then
			grep -Fq 'default=5' "$MINIX_SRC/releasetools/release.functions"
		else
			grep -Fq 'default=1' "$MINIX_SRC/releasetools/release.functions"
		fi &&
		! grep -Fq 'cdproberoot=1' "$MINIX_SRC/releasetools/release.functions"
		;;
	minix-3.3.0-girotron-boot-diagnostics.patch)
		grep -Fq 'banner=GIROTRON BUILD ID:' \
			"$MINIX_SRC/releasetools/release.functions" &&
		grep -Fq 'menu=1 - GiroTron Desktop (VBE;' \
				"$MINIX_SRC/releasetools/release.functions" &&
			grep -Fq 'menu=2 - USB experimental (xHCI;' \
				"$MINIX_SRC/releasetools/release.functions" &&
			grep -Fq 'girotron_usb_experimental=yes' \
				"$MINIX_SRC/releasetools/release.functions" &&
			grep -Fq 'menu=3 - Shell MINIX (login;' \
				"$MINIX_SRC/releasetools/release.functions" &&
			grep -Fq 'menu=4 - GiroTron Desktop reduzido (VBE 800x600x16;' \
				"$MINIX_SRC/releasetools/release.functions" &&
		if [ "${GIROTRON_IMGRD_DIAGNOSTICS:-0}" = "1" ]; then
			grep -Fq 'menu=5 - Diagnostico imgrd (VGA;' \
				"$MINIX_SRC/releasetools/release.functions" &&
			test "$(grep -c '^menu=' \
				"$MINIX_SRC/releasetools/release.functions")" -eq 5
		else
			test "$(grep -c '^menu=' \
				"$MINIX_SRC/releasetools/release.functions")" -eq 4
		fi
		;;
	minix-3.3.0-girotron-direct-imgrd-root.patch)
		if [ "${GIROTRON_PRESERVE_BOOT_CONFIG:-0}" = "1" ]; then
			grep -Fq 'printroot -r`" != /dev/imgrd' "$MINIX_SRC/etc/rc"
		else
			( grep -Fq 'rootdevname=imgrd console=tty00' \
				"$MINIX_SRC/releasetools/release.functions" ||
			  grep -Fq 'rootdevname=imgrd console=console' \
				"$MINIX_SRC/releasetools/release.functions" ) &&
			! grep -Fq 'ramimagename=imgrd' \
				"$MINIX_SRC/releasetools/release.functions" &&
			grep -Fq 'printroot -r`" != /dev/imgrd' "$MINIX_SRC/etc/rc"
		fi
		;;
	minix-3.3.0-girotron-direct-imgrd-fsmod.patch)
		grep -Fq '"rootdevname=imgrd"' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c" &&
		grep -Fq 'ram_root_requested(args)' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c"
		;;
	minix-3.3.0-girotron-bios-diskbuf.patch)
		grep -Fq '#define DISKBUFSIZE (64 * 512)' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/diskbuf.h" &&
		grep -Fq 'diskbufp = (char *)(((u_long)buffer + 0x7fff) & ~0x7fffUL);' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/diskbuf.c"
		;;
	minix-3.3.0-vm-boot-elf-diagnostic.patch)
		grep -Fq 'failed: error %d' "$MINIX_SRC/minix/servers/vm/main.c"
		;;
	minix-3.3.0-girotron-ramroot-fsmod.patch)
		grep -Fq 'ram_root_requested' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c" &&
		grep -Fq 'load_fsmod && fsmod != NULL' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c" &&
		grep -Fq '!ram_root_requested(args)' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c"
		;;
	minix-3.3.0-girotron-ramroot-devnodes.patch)
		grep -Fq 'RAMROOT_EXTRA_MTREE' \
			"$MINIX_SRC/releasetools/x86_hdimage.sh" &&
		grep -Fq 'cat "${RAMROOT_EXTRA_MTREE}"' \
			"$MINIX_SRC/releasetools/x86_hdimage.sh"
		;;
	minix-3.3.0-girotron-ramroot-devnodes-convert.patch)
		grep -Fq 'cat "${RAMROOT_EXTRA_MTREE}" >> ${IMG_DIR}/input.raw' \
			"$MINIX_SRC/releasetools/x86_hdimage.sh" &&
		grep -Fq '< ${IMG_DIR}/input.raw' \
			"$MINIX_SRC/releasetools/x86_hdimage.sh"
		;;
	minix-3.3.0-girotron-branding.patch)
		grep -Fq 'BEM-VINDO AO GIROTRON' \
			"$MINIX_SRC/minix/commands/girotron/girotron_desktop.c" &&
		grep -Fq 'GIROTRON - DESKTOP EXPERIMENTAL' \
			"$MINIX_SRC/minix/commands/girotron/girotron_desktop.c"
		;;
	minix-3.3.0-girotron-desktop-ready.patch)
		grep -Fq '/var/run/girotron.desktop.ready' \
			"$MINIX_SRC/minix/commands/girotron/girotron_desktop.c" &&
		grep -Fq 'publish_desktop_ready();' \
			"$MINIX_SRC/minix/commands/girotron/girotron_desktop.c"
		;;
	minix-3.3.0-girotron-boot-module-read.patch)
		grep -Fq 'pread(fd, (void *)(uintptr_t)image_end, bm->bm_len)' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c" &&
		grep -Fq 'nread < 0 || nread != bm->bm_len' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/exec.c"
		;;
	minix-3.3.0-girotron-bios-readahead-eof.patch)
		grep -Fq 'if (!cold && maxsecs > num)' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/biosdisk_ll.c" &&
		grep -Fq 'maxsecs = num;' \
			"$MINIX_SRC/sys/arch/i386/stand/lib/biosdisk_ll.c"
		;;
	*)
		return 1
		;;
	esac
}

normalize_acpi_poweroff_prototype()
{
	python3 - "$MINIX_SRC/minix/kernel/arch/i386/acpi.h" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
contents = path.read_text()
prototype = "void acpi_init_poweroff(void);"
anchor = "void acpi_init(void);\n"
if contents.count(prototype) > 1 or contents.count(anchor) != 1:
    raise SystemExit("Unexpected ACPI header; refusing prototype relocation")
if prototype in contents:
    contents = contents.replace(prototype + "\n", "", 1)
contents = contents.replace(anchor, anchor + prototype + "\n", 1)
path.write_text(contents)
PY
}

copy_missing_tree "$PROJECT_DIR/minix/servers/girotron" \
	"$MINIX_SRC/minix/servers/girotron"
copy_missing_tree "$PROJECT_DIR/minix/commands/girotron" \
	"$MINIX_SRC/minix/commands/girotron"
sync_girotron_file "$PROJECT_DIR/minix/servers/girotron/main.c" \
	"$MINIX_SRC/minix/servers/girotron/main.c" \
	"girotron-hdc: raw device %s is unavailable" \
	"GIROTRON_HDC: FORMAT_BEGIN" \
	"${GIROTRON_HDC_MAIN_FILE_IS_OVERRIDE:-0}"
sync_girotron_file "$PROJECT_DIR/minix/servers/girotron/raw_device.c" \
	"$MINIX_SRC/minix/servers/girotron/raw_device.c" \
	"RAW_TEST: MBR_READ" "GIROTRON_HDC: MBR_READ"
sync_girotron_file "$PROJECT_DIR/minix/servers/girotron/raw_device.h" \
	"$MINIX_SRC/minix/servers/girotron/raw_device.h" \
	"uint64_t disk_sectors;" "uint64_t cylinder_sectors;"
sync_girotron_file "$PROJECT_DIR/minix/servers/girotron/girotron_hdc_region.c" \
	"$MINIX_SRC/minix/servers/girotron/girotron_hdc_region.c" \
	"int girotron_hdc_region_open(" "int girotron_hdc_region_validate_capacity("
sync_girotron_file "$PROJECT_DIR/minix/servers/girotron/store.c" \
	"$MINIX_SRC/minix/servers/girotron/store.c" \
	"static int append_record(" "static int append_raw_record("
sync_girotron_file "$PROJECT_DIR/minix/servers/girotron/Makefile" \
	"$MINIX_SRC/minix/servers/girotron/Makefile" \
	"SRCS=	main.c store.c" "girotron_hdc_raw.c"
sync_girotron_file "$PROJECT_DIR/minix/include/minix/girotron_hdc.h" \
	"$MINIX_SRC/minix/include/minix/girotron_hdc.h" \
	"int girotron_hdc_store_init(" "girotron_hdc_store_init_raw"
sync_girotron_file "$PROJECT_DIR/minix/include/minix/girotron_hdc_region.h" \
	"$MINIX_SRC/minix/include/minix/girotron_hdc_region.h" \
	"int girotron_hdc_region_open(" "int girotron_hdc_region_validate_capacity("
sync_girotron_file "$PROJECT_DIR/minix/include/minix/girotron_ipc.h" \
	"$MINIX_SRC/minix/include/minix/girotron_ipc.h" \
	"GIROTRON_HDC_RAW_DEVICE_DEFAULT" \
	"GIROTRON_HDC_RAW_DEVICE_UNCONFIGURED"
sync_girotron_file "$PROJECT_DIR/minix/commands/girotron/girotron.c" \
	"$MINIX_SRC/minix/commands/girotron/girotron.c" \
	"static int run_tinypy(" \
	"static int run_vga_ui" \
	"${GIROTRON_COMMAND_FILE_IS_OVERRIDE:-0}"
sync_girotron_file "$PROJECT_DIR/minix/commands/girotron/girotron_ipc_client.c" \
	"$MINIX_SRC/minix/commands/girotron/girotron_ipc_client.c" \
	"int girotron_ipc_status(" "GIROTRON_HDC_STATE_ENDPOINT_ABSENT"
sync_girotron_file "$PROJECT_DIR/minix/commands/girotron/girotron_desktop.c" \
	"$MINIX_SRC/minix/commands/girotron/girotron_desktop.c" \
	"GiroTron Desktop ativo em" \
	"GIROTRON_INPUT_SOURCES" \
	"${GIROTRON_DESKTOP_FILE_IS_OVERRIDE:-0}"
if [ "${GIROTRON_RC_FILE_IS_OVERRIDE:-0}" = "1" ]; then
	echo "Using explicit GiroTron RC override: ${GIROTRON_RC_FILE:-unknown}"
else
	sync_girotron_file "$PROJECT_DIR/minix/releasetools/girotron_x86.rc" \
		"$MINIX_SRC/girotron_x86.rc" \
		"start_pci_service()" \
		"PCI starts only on this explicit HDC path"
fi
	usb_hid_override=${GIROTRON_USB_HID_FILE_IS_OVERRIDE:-0}
	sync_girotron_file "$PROJECT_DIR/minix/drivers/usb/usb_hid/Makefile" \
		"$MINIX_SRC/minix/drivers/usb/usb_hid/Makefile" \
		"PROG= usb_hid" ".include <minix.service.mk>" "$usb_hid_override"
	sync_girotron_file "$PROJECT_DIR/minix/drivers/usb/usb_hid/usb_hid.c" \
		"$MINIX_SRC/minix/drivers/usb/usb_hid/usb_hid.c" \
		"static struct usb_hid_state state;" \
		"USB_HID: service label=%s kind=%s" "$usb_hid_override"
	sync_girotron_file "$PROJECT_DIR/minix/drivers/usb/usb_hid/usb_hid.conf" \
		"$MINIX_SRC/minix/drivers/usb/usb_hid/usb_hid.conf" \
		"service usb_hid" "ipc" "$usb_hid_override"
	sync_girotron_file "$PROJECT_DIR/minix/drivers/usb/usb_hid/usb_hid.cfg" \
		"$MINIX_SRC/minix/drivers/usb/usb_hid/usb_hid.cfg" \
		"usb_driver usb_keyboard" "usb_driver usb_mouse" "$usb_hid_override"
copy_verified_file minix/drivers/usb/usbd/base/i386/Makefile
copy_verified_file minix/drivers/usb/usbd/base/i386/usbd_i386.c
copy_verified_file minix/drivers/usb/usbd/hcd/xhci/xhci.c
cp -n "$PROJECT_DIR"/minix/include/minix/girotron_*.h \
	"$MINIX_SRC/minix/include/minix/"
minixai_header=$MINIX_SRC/minix/include/minix/minixai.h
if [ -e "$minixai_header" ]; then
	if ! cmp -s "$PROJECT_DIR/minix/include/minix/minixai.h" \
	    "$minixai_header"; then
		echo "MINIXAI header differs from the packaged version" >&2
		exit 1
	fi
else
	cp -- "$PROJECT_DIR/minix/include/minix/minixai.h" \
		"$minixai_header"
fi

apply_patch_file minix-3.3.0-girotron-smp-max-cpus.patch
apply_patch_file minix-3.3.0-smp-acpi-init-order.patch
apply_patch_file minix-3.3.0-smp-acpi-split-init.patch
normalize_acpi_poweroff_prototype
apply_patch_file minix-3.3.0-smp-ap-idt-copy.patch
apply_patch_file minix-3.3.0-smp-percpu-entry-msr.patch
apply_patch_file minix-3.3.0-smp-ap-startup-tsc-timeout.patch
apply_patch_file minix-3.3.0-smp-ap-startup-poll-bound.patch
apply_patch_file minix-3.3.0-smp-ap-startup-no-tsc.patch
apply_patch_file minix-3.3.0-smp-entry-stack-sync.patch
apply_patch_file minix-3.3.0-smp-ap-boot-stages.patch
apply_patch_file minix-3.3.0-smp-enable-apic-default.patch
apply_patch_file minix-3.3.0-smp-init-sipi-protocol.patch
apply_patch_file minix-3.3.0-smp-target-init-deassert.patch
apply_patch_file minix-3.3.0-sys-ai.patch
apply_patch_file minix-3.3.0-sys-ai-windows.patch
apply_patch_file minix-3.3.0-sys-ai-vm-config.patch
apply_patch_file minix-3.3.0-sys-ai-self-migration.patch
apply_patch_file minix-3.3.0-sys-ai-self-migration-trace.patch
apply_patch_file minix-3.3.0-sys-ai-self-migration-preempt.patch
apply_patch_file minix-3.3.0-sys-ai-fpu-migration.patch
apply_patch_file minix-3.3.0-sys-ai-single-wakeup.patch
apply_patch_file minix-3.3.0-sys-ai-deferred-handoff.patch
apply_patch_file minix-3.3.0-sys-ai-service.patch
if [ "$GIROTRON_AVX" = "1" ]; then
	apply_patch_file minix-3.3.0-xsave-avx.patch
fi
if [ "$GIROTRON_PAE" = "1" ]; then
	apply_patch_file minix-3.3.0-pae-i386.patch
	apply_patch_file minix-3.3.0-pae-kinfo-abi.patch
	apply_patch_file minix-3.3.0-pae-vm-mapphys-width.patch
	apply_patch_file minix-3.3.0-pae-fb-vbe-bar-fallback.patch
	apply_patch_file minix-3.3.0-pae-fb-pci-acl.patch
	apply_patch_file minix-3.3.0-pae-vm-region-end.patch
	apply_patch_file minix-3.3.0-pae-vm-ondemand-boot.patch
	apply_patch_file minix-3.3.0-pae-vbe-probe.patch
	apply_patch_file minix-3.3.0-pae-probe-silent-init-trace.patch
	apply_patch_file minix-3.3.0-pae-probe-silent-stub.patch
	apply_patch_file minix-3.3.0-pae-probe-cr3-debug.patch
	apply_patch_file minix-3.3.0-pae-framebuffer-map.patch
	apply_patch_file minix-3.3.0-pae-probe-serial.patch
	apply_patch_file minix-3.3.0-pae-vm-click-index.patch
	apply_patch_file minix-3.3.0-pae-vm-alloc-diagnostic.patch
	apply_patch_file minix-3.3.0-pae-vm-segv-context-diag.patch
	apply_patch_file minix-3.3.0-pae-vm-pagefault-probe.patch
	apply_patch_file minix-3.3.0-pae-exception-sigsegv-diag.patch
	apply_patch_file minix-3.3.0-pae-exception-signal-delivery-fix.patch
	apply_patch_file minix-3.3.0-pae-pagefault-context-diag.patch
	apply_patch_file minix-3.3.0-pae-pagefault-context-debugcon.patch
	apply_patch_file minix-3.3.0-pae-signal-source-diag.patch
	apply_patch_file minix-3.3.0-pae-rs-endpoint-diag.patch
	apply_patch_file minix-3.3.0-pae-rs-endpoint-debugcon.patch
	apply_patch_file minix-3.3.0-pae-rs-endpoint-state.patch
	apply_patch_file minix-3.3.0-pae-rs-receive-state.patch
	apply_patch_file minix-3.3.0-pae-rs-exit-debugcon.patch
	apply_patch_file minix-3.3.0-pae-ipc-dead-destination-diag.patch
	apply_patch_file minix-3.3.0-pae-rs-up-stage-trace.patch
	apply_patch_file minix-3.3.0-pae-rs-debugcon-io.patch
	apply_patch_file minix-3.3.0-pae-rs-up-debugcon.patch
	apply_patch_file minix-3.3.0-pae-rs-up-label-debugcon.patch
	apply_patch_file minix-3.3.0-pae-acpi-startup-debugcon.patch
	apply_patch_file minix-3.3.0-pae-acpi-map-failed-guard.patch
	apply_patch_file minix-3.3.0-pae-acpi-map-failed-sentinel.patch
	apply_patch_file minix-3.3.0-pae-rs-up-reply-debugcon.patch
	apply_patch_file minix-3.3.0-pae-rs-start-service-debugcon.patch
	apply_patch_file minix-3.3.0-pae-rs-publish-service-debugcon.patch
	apply_patch_file minix-3.3.0-pae-vm-scattered-phys.patch
	apply_patch_file minix-3.3.0-vfs-worker-lost-wakeup.patch
fi
apply_patch_file minix-3.3.0-pm-exit-trace.patch
apply_patch_file minix-3.3.0-pm-exit-trace-diagctl.patch
apply_patch_file minix-3.3.0-girotron.patch
apply_patch_file minix-3.3.0-girotron-raw-headers.patch
apply_patch_file minix-3.3.0-girotron-vbe-handoff.patch
# GiroTron: o patch hide-fb-bootlogo foi RETIRADO. Era incompleto (so removia
# a chamada ao logo de arranque) e nunca chegava a aplicar (sem caso em
# patch_marker_present). Foi substituido pela sincronizacao de
# minix/drivers/video/fb/fb.c em _tools/Build-GiroTron-15b-UsbDrivers-Image.sh,
# que torna o driver transparente (sem logo de arranque nem de reinicio).
# apply_patch_file minix-3.3.0-girotron-hide-fb-bootlogo.patch
apply_patch_file minix-3.3.0-vbe-rgb565.patch
apply_patch_file minix-3.3.0-girotron-vbe-deferred.patch
apply_patch_file minix-3.3.0-girotron-branding.patch
apply_patch_file minix-3.3.0-girotron-desktop-ready.patch
apply_patch_file minix-3.3.0-pckbd-mouse-enable.patch
apply_patch_file minix-3.3.0-pckbd-io-error-guards.patch
apply_patch_file minix-3.3.0-input-init-trace.patch
apply_patch_file minix-3.3.0-input-main-trace.patch
apply_patch_file minix-3.3.0-pci-sys-getmachine-diagnostic.patch
apply_patch_file minix-3.3.0-pci-sys-getmachine-error-propagation.patch
apply_patch_file minix-3.3.0-pci-init-stage-trace.patch
apply_patch_file minix-3.3.0-pci-init-progress-trace.patch
apply_patch_file minix-3.3.0-pci-init-progress-trace-fix.patch
apply_patch_file minix-3.3.0-pci-acpi-endpoint-trace.patch
apply_patch_file minix-3.3.0-pci-init-trace-libc.patch
apply_patch_file minix-3.3.0-pci-init-debugcon.patch
apply_patch_file minix-3.3.0-pci-acl-error-propagation.patch
# GiroTron: o varrimento PCI nao pode falar com o ACPI antes de ele estar
# pronto; caso contrario o pedido de IRQ prendia o init do PCI e, por arrasto,
# o RS ao publicar o framebuffer (desktop nunca arrancava).
apply_patch_file minix-3.3.0-pae-pci-acpi-scan-tolerant.patch
apply_patch_file minix-3.3.0-pae-acpi-ready-notify.patch
pckbd_source=$MINIX_SRC/minix/drivers/hid/pckbd/pckbd.c
if grep -Fq 'retrying after RESEND' "$pckbd_source"; then
	git -C "$MINIX_SRC" apply --reverse --ignore-whitespace \
		"$PROJECT_DIR/minix/patches/minix-3.3.0-pckbd-aux-resend.patch"
	echo "Reverted experimental PCKBD AUX resend; retained mouse-enable support"
fi
if grep -Fq 'retrying after RESEND' "$pckbd_source" ||
   ! grep -Fq 'Enable mouse data reporting' "$pckbd_source"; then
	echo "PCKBD must have mouse-enable support without experimental AUX retry" >&2
	exit 1
fi
apply_patch_file minix-3.3.0-usbd-root-ports.patch
apply_patch_file minix-3.3.0-usbd-event-guard.patch
apply_patch_file minix-3.3.0-usbd-scheduler-init-order.patch
apply_patch_file minix-3.3.0-usbd-i386.patch
apply_patch_file minix-3.3.0-usbd-i386-config.patch
# The UHCI control-completion changes (uhci.c + hcd.c markers) are already in
# the tree; the combined diff is kept as documentation but is not re-applied,
# because git apply --check refuses it once the tree carries the changes.
# apply_patch_file minix-3.3.0-uhci-control-completion.patch
apply_patch_file minix-3.3.0-usbd-startup-trace.patch
apply_patch_file minix-3.3.0-usbd-restart-init.patch
apply_patch_file minix-3.3.0-usbd-post-hcd-trace.patch
apply_patch_file minix-3.3.0-usbd-active-trace.patch
apply_patch_file minix-3.3.0-usbd-xhci-port-trace.patch
apply_patch_file minix-3.3.0-usbd-xhci-register-order.patch
apply_patch_file minix-3.3.0-usbd-xhci-enum-trace.patch
apply_patch_file minix-3.3.0-usbd-enumeration-progress-trace-v2.patch
apply_patch_file minix-3.3.0-usbd-set-address-trace.patch
apply_patch_file minix-3.3.0-usbd-control-wait-trace.patch
apply_patch_file minix-3.3.0-usbd-xhci-endpoint-direct-dispatch.patch
apply_patch_file minix-3.3.0-usbd-xhci-bulk-trace.patch
apply_patch_file minix-3.3.0-usb-storage-diagnostic-output.patch
apply_patch_file minix-3.3.0-usb-storage-endpoint-trace.patch
apply_patch_file minix-3.3.0-usb-storage-parser-diagnostic-trace.patch
apply_patch_file minix-3.3.0-usb-storage-config-length.patch
apply_patch_file minix-3.3.0-usb-storage-capacity.patch
apply_patch_file minix-3.3.0-usb-storage-safecopy-trace.patch
apply_patch_file minix-3.3.0-usb-storage-block-transfer-trace.patch
apply_patch_file minix-3.3.0-usb-storage-callback-rate-limit.patch
apply_patch_file minix-3.3.0-usb-storage-read-progress-trace.patch
apply_patch_file minix-3.3.0-usb-storage-read-stage-trace.patch
apply_patch_file minix-3.3.0-usb-storage-multi-device.patch
apply_patch_file minix-3.3.0-usb-console-trace-noop.patch
apply_patch_file minix-3.3.0-usbd-enable-serial-trace.patch
apply_patch_file minix-3.3.0-usbd-trace-stdio.patch
apply_patch_file minix-3.3.0-usb-register-ep-perm-trace.patch
apply_patch_file minix-3.3.0-usb-async-driver-announce.patch
apply_patch_file minix-3.3.0-ddekit-usb-queue-before-init.patch
apply_patch_file minix-3.3.0-ddekit-usb-input-queue-range.patch
apply_patch_file minix-3.3.0-ddekit-usb-device-connect-serialization.patch
apply_patch_file minix-3.3.0-usb-dispatch-trace.patch
apply_patch_file minix-3.3.0-usb-hid-dispatch-fix.patch
# Revertido: com o AVX corrigido, o OHCI forçado deve transferir (o ecra preto
# era o travamento do xsetbv, nao a tomada do OHCI). Guard desativado.
# apply_patch_file minix-3.3.0-usb-forced-legacy-optin.patch
apply_patch_file minix-3.3.0-devmand-usb-driver-start-check.patch
apply_patch_file minix-3.3.0-devmand-async-driver-start.patch
apply_patch_file minix-3.3.0-devmand-dispatch-trace.patch
apply_patch_file minix-3.3.0-devmand-match-specificity.patch
apply_patch_file minix-3.3.0-xhci-multi-device.patch
apply_patch_file minix-3.3.0-xhci-phase0-guard.patch
apply_patch_file minix-3.3.0-xhci-transfer-event-trace.patch
apply_patch_file minix-3.3.0-xhci-event-lock.patch
apply_patch_file minix-3.3.0-xhci-pci-deinit-prototype.patch
apply_patch_file minix-3.3.0-hcd-interrupt-interval.patch
apply_patch_file minix-3.3.0-xhci-interrupt-interval.patch
apply_patch_file minix-3.3.0-usb-storage-mfs-ipc.patch
apply_patch_file minix-3.3.0-mfs-block-safecopy-trace.patch
apply_patch_file minix-3.3.0-mfs-block-safecopy-serial-trace.patch
apply_patch_file minix-3.3.0-mfs-bdev-request-trace.patch
apply_patch_file minix-3.3.0-mfs-trace-no-vfs-reentry.patch
apply_patch_file minix-3.3.0-mfs-vfs-grant-error-context.patch
apply_patch_file minix-3.3.0-mfs-vfs-request-trace.patch
apply_patch_file minix-3.3.0-imgrd-visible-iovec-diagnostic.patch
apply_patch_file minix-3.3.0-imgrd-all-requests-console.patch
# This optional detail patch targets a different sys_safecopyfrom implementation;
# the active tree retains the visible request/error diagnostics above.
# apply_patch_file minix-3.3.0-imgrd-iovec-validation-diagnostic.patch
apply_patch_file minix-3.3.0-imgrd-iovec-einval-fallback.patch
apply_patch_file minix-3.3.0-ddekit-pci-i386.patch
apply_patch_file minix-3.3.0-i386-generated-kernel-headers.patch
apply_patch_file minix-3.3.0-usb-hub-port-cap.patch
apply_patch_file minix-3.3.0-usb-root-boot.patch
apply_patch_file minix-3.3.0-girotron-ramroot.patch
apply_patch_file minix-3.3.0-girotron-ramdisk-storage-deferred.patch
apply_patch_file minix-3.3.0-girotron-ramdisk-acpi-required.patch
apply_patch_file minix-3.3.0-girotron-ramdisk-input-deferred.patch
apply_patch_file minix-3.3.0-girotron-ramroot-compress.patch
apply_patch_file minix-3.3.0-girotron-ramroot-progress.patch
apply_patch_file minix-3.3.0-girotron-ramroot-read-progress.patch
apply_patch_file minix-3.3.0-girotron-ramroot-read-completion.patch
if [ "$GIROTRON_PAE" = "1" ]; then
	apply_patch_file minix-3.3.0-pae-memory-map.patch
	apply_patch_file minix-3.3.0-pae-tty-phys-address.patch
	apply_patch_file minix-3.3.0-ddekit-pae-phys.patch
fi
apply_patch_file minix-3.3.0-girotron-ramroot-vfs-mount-progress.patch
apply_patch_file minix-3.3.0-girotron-init-progress.patch
apply_patch_file minix-3.3.0-girotron-init-noctty-debug.patch
apply_patch_file minix-3.3.0-girotron-init-runcom-trace.patch
apply_patch_file minix-3.3.0-girotron-init-skip-dtr-delay-diag.patch
apply_patch_file minix-3.3.0-girotron-init-runcom-exit-status-diag.patch
apply_patch_file minix-3.3.0-girotron-init-schedule.patch
apply_patch_file minix-3.3.0-girotron-init-ipc.patch
apply_patch_file minix-3.3.0-girotron-init-ipc-completion.patch
apply_patch_file minix-3.3.0-girotron-init-ipc-trace.patch
apply_patch_file minix-3.3.0-girotron-init-ipc-trace-expand.patch
apply_patch_file minix-3.3.0-girotron-boot-diagnostics.patch
apply_patch_file minix-3.3.0-girotron-boot-default.patch
apply_patch_file minix-3.3.0-girotron-direct-imgrd-root.patch
apply_patch_file minix-3.3.0-girotron-vga-console.patch
apply_patch_file minix-3.3.0-girotron-ramroot-fsmod.patch
apply_patch_file minix-3.3.0-girotron-direct-imgrd-fsmod.patch
apply_patch_file minix-3.3.0-girotron-bios-diskbuf.patch
apply_patch_file minix-3.3.0-vm-boot-elf-diagnostic.patch
apply_patch_file minix-3.3.0-girotron-ramroot-devnodes.patch
apply_patch_file minix-3.3.0-girotron-ramroot-devnodes-convert.patch
apply_patch_file minix-3.3.0-girotron-boot-module-read.patch
apply_patch_file minix-3.3.0-girotron-bios-readahead-eof.patch
apply_patch_file minix-3.3.0-pae-bsp-cpuid-fix.patch
# TEMP_DISABLED apply_patch_file minix-3.3.0-pae-clock-tick-instrumentation.patch

echo "GiroTron patches are ready. The boot image uses BIOS-loaded kernel modules, a RAM root, and a larger BIOS read-ahead buffer; USB host drivers are not needed to mount the root filesystem."
