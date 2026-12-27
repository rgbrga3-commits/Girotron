#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PROJECT_DIR=$SCRIPT_DIR
ISO=${1:-"$PROJECT_DIR/_tools/downloads/girotron-minix-desktop-menu.iso"}
OUTPUT=${2:-"$PROJECT_DIR/_tools/downloads/girotron-minix-desktop-usb.img"}
MINIX_SRC=${MINIX_SRC:-/root/minix-src}
MINIX_OBJ=${MINIX_OBJ:-/root/obj.i386}
TOOLDIR=${TOOLDIR:-$MINIX_OBJ/tooldir.Linux-4.4.0-19041-Microsoft-x86_64}
NBMAKE_I386=${NBMAKE_I386:-$TOOLDIR/bin/nbmake-i386}
BOOTXX_CD9660=${BOOTXX_CD9660:-$MINIX_OBJ/destdir.i386/usr/mdec/bootxx_cd9660}
ASSEMBLER=${AS:-as}
LINKER=${LD:-ld}

for tool in "$ASSEMBLER" "$LINKER" python3 dd cp mv sha256sum realpath; do
	if ! command -v "$tool" >/dev/null 2>&1; then
		echo "Required tool not found: $tool" >&2
		exit 1
	fi
done

if [ ! -x "$NBMAKE_I386" ]; then
	echo "MINIX i386 make wrapper not found: $NBMAKE_I386" >&2
	exit 1
fi

if [ ! -f "$ISO" ]; then
	echo "Desktop ISO not found: $ISO" >&2
	exit 1
fi

CD_BOOT_SOURCE=$MINIX_SRC/sys/arch/i386/stand/cdboot/cdboot.S
STAGED_SOURCE=$MINIX_SRC/sys/arch/i386/stand/cdboot/girotron_usb_cdboot.S
if [ ! -f "$CD_BOOT_SOURCE" ]; then
	echo "MINIX CD boot source not found: $CD_BOOT_SOURCE" >&2
	exit 1
fi
if [ -e "$STAGED_SOURCE" ]; then
	echo "Temporary MINIX build source already exists: $STAGED_SOURCE" >&2
	echo "Remove it only after confirming no USB image build is using it." >&2
	exit 1
fi
if [ ! -f "$BOOTXX_CD9660" ]; then
	echo "MINIX CD boot loader not found: $BOOTXX_CD9660" >&2
	exit 1
fi

mkdir -p "$(dirname -- "$OUTPUT")"
ISO=$(realpath -- "$ISO")
OUTPUT_DIR=$(CDPATH= cd -- "$(dirname -- "$OUTPUT")" && pwd)
OUTPUT=$OUTPUT_DIR/$(basename -- "$OUTPUT")
BOOTXX_CD9660=$(realpath -- "$BOOTXX_CD9660")

if [ "$ISO" = "$OUTPUT" ]; then
	echo "Output must differ from the source ISO." >&2
	exit 1
fi

TEMP_DIR=$(mktemp -d "$OUTPUT_DIR/.girotron-usb.XXXXXX")
cleanup() {
	if [ -n "${STAGED_SOURCE:-}" ] && [ -f "$STAGED_SOURCE" ]; then
		rm -f -- "$STAGED_SOURCE"
	fi
	rm -rf -- "$TEMP_DIR"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

python3 - "$CD_BOOT_SOURCE" "$TEMP_DIR/girotron_usb_cdboot.S" <<'PY'
from pathlib import Path
import sys

source_path, output_path = map(Path, sys.argv[1:])
source = source_path.read_text()
old = """#define MAX_SECTORS (0x10000/BLOCK_SIZE)
read_sectors:
\tpushal
\tmovl\t%eax, edd_lba
\tshrl\t$4, %ebx\t\t/* Convert buffer addr to seg:0 */
\tmovw\t%bx, edd_segment
1:\tmovb\t%dh, edd_nsecs
\tcmpb\t$MAX_SECTORS, %dh
\tjle\t2f\t\t\t/* j if less than 64k */
\tmovb\t$MAX_SECTORS, edd_nsecs\t/* Read 32 sectors - 64k bytes */
2:\tmovb\tboot_drive, %dl
\tmovw\t$edd_packet, %si
read_again:
\tmovb\t$0x42, %ah
\tpush\t%dx\t\t\t/* bios shouldn't kill %dh, but ... */
\tint\t$0x13
\tpop\t%dx\t\t\t/* ... better safe than sorry! */
\tjc\tread_fail
\taddw\t$0x1000, edd_segment\t/* Advance segment addr by 64k bytes */
\taddl\t$MAX_SECTORS, edd_lba\t/* And sector number to match */
\tsub\tedd_nsecs, %dh\t\t/* Number of sectors remaining */
\tjnz\t1b\t\t\t
\tpopal
\tret
"""
new = """/* Keep BIOS EDD requests below the 128-sector transfer limit. */
#define MAX_BLOCKS (0x10000/BLOCK_SIZE - 1)
read_sectors:
\tpushal
\tmovl\t%eax, edd_lba
\tshll\t$2, edd_lba\t\t/* BIOS USB disks use 512-byte sectors */
\tshrl\t$4, %ebx\t\t/* Convert buffer addr to seg:0 */
\tmovw\t%bx, edd_segment
1:\tmovb\t%dh, edd_blocks
\tcmpb\t$MAX_BLOCKS, %dh
\tjbe\t2f
\tmovb\t$MAX_BLOCKS, edd_blocks
2:\tmovzbl\tedd_blocks, %eax
\tshll\t$2, %eax
\tmovw\t%ax, edd_nsecs
\tmovb\tboot_drive, %dl
\tmovw\t$edd_packet, %si
read_again:
\tmovb\t$0x42, %ah
\tpush\t%dx\t\t\t/* bios shouldn't kill %dh, but ... */
\tint\t$0x13
\tpop\t%dx\t\t\t/* ... better safe than sorry! */
\tjc\tread_fail
\taddw\t$(MAX_BLOCKS * (BLOCK_SIZE / 16)), edd_segment
\taddl\t$(MAX_BLOCKS * 4), edd_lba
\tsubb\tedd_blocks, %dh
\tjnz\t1b\t\t\t
\tpopal
\tret
"""
if source.count(old) != 1:
    raise SystemExit("MINIX CD boot read routine has changed; refusing to build USB loader")
source = source.replace(old, new, 1)
old_data = """edd_nsecs:\t.word\t0\t\t/* Number of sectors to transfer */
edd_offset:\t.word\t0
edd_segment:\t.word\t0
edd_lba:\t.quad\t0
"""
new_data = """edd_nsecs:\t.word\t0\t\t/* Number of 512-byte BIOS sectors */
edd_offset:\t.word\t0
edd_segment:\t.word\t0
edd_lba:\t.quad\t0
edd_blocks:\t.byte\t0
"""
if source.count(old_data) != 1:
    raise SystemExit("MINIX CD boot packet data has changed; refusing to build USB loader")
output_path.write_text(source.replace(old_data, new_data, 1))
PY

cp -- "$TEMP_DIR/girotron_usb_cdboot.S" "$STAGED_SOURCE"
"$ASSEMBLER" --32 -o "$TEMP_DIR/usb-mbr.o" \
	"$SCRIPT_DIR/minix/releasetools/girotron_usb_mbr.S"
"$LINKER" -m elf_i386 -Ttext 0x7c00 --oformat binary \
	-e _start -o "$TEMP_DIR/usb-mbr.bin" "$TEMP_DIR/usb-mbr.o"

(
	cd "$MINIX_SRC/sys/arch/i386/stand/cdboot"
	"$NBMAKE_I386" PROG=bootxx_cd9660_usb \
		SRCS=girotron_usb_cdboot.S \
		AFLAGS.girotron_usb_cdboot.S=-Wa,--divide all
)
rm -f -- "$STAGED_SOURCE"
BOOTXX_USB_OBJDIR=$(
	cd "$MINIX_SRC/sys/arch/i386/stand/cdboot"
	"$NBMAKE_I386" -V .OBJDIR
)
BOOTXX_USB=$BOOTXX_USB_OBJDIR/bootxx_cd9660_usb
if [ ! -f "$BOOTXX_USB" ]; then
	echo "USB-compatible MINIX boot loader was not built: $BOOTXX_USB" >&2
	exit 1
fi

python3 - "$ISO" "$BOOTXX_CD9660" "$TEMP_DIR/usb-mbr.bin" "$BOOTXX_USB" <<'PY'
import os
import struct
import sys

iso_path, cd_bootxx_path, mbr_path, usb_bootxx_path = sys.argv[1:]
if os.path.getsize(mbr_path) != 512:
    raise SystemExit("Generated USB boot sector must be exactly 512 bytes")

with open(mbr_path, "rb") as mbr_file:
    mbr = mbr_file.read()
if mbr[510:512] != b"\x55\xaa":
    raise SystemExit("Generated USB boot sector has no BIOS signature")

with open(cd_bootxx_path, "rb") as boot_file:
    cd_bootxx = boot_file.read()
if len(cd_bootxx) != 2048:
    raise SystemExit("MINIX bootxx_cd9660 must be exactly 2048 bytes")
with open(usb_bootxx_path, "rb") as boot_file:
    usb_bootxx = boot_file.read()
if len(usb_bootxx) != 2048:
    raise SystemExit("USB-compatible MINIX boot loader must be exactly 2048 bytes")

if os.path.getsize(iso_path) % 2048:
    raise SystemExit("Source ISO size must be a multiple of 2048 bytes")

with open(iso_path, "rb") as iso_file:
    iso_mbr = iso_file.read(512)
    partition_table = iso_mbr[446:510]
    iso_file.seek(16 * 2048)
    if iso_file.read(7) != b"\x01CD001\x01":
        raise SystemExit("Source image has no ISO-9660 primary descriptor")
    iso_file.seek(17 * 2048)
    boot_record = iso_file.read(2048)
    if boot_record[7:39].rstrip(b"\0 ") != b"EL TORITO SPECIFICATION":
        raise SystemExit("Source image has no El Torito boot record")
    catalog_lba = struct.unpack_from("<I", boot_record, 71)[0]
    iso_file.seek(catalog_lba * 2048)
    catalog = iso_file.read(64)
    if len(catalog) != 64 or catalog[30:32] != b"\x55\xaa":
        raise SystemExit("Source image has an invalid El Torito catalog")
    boot_entry = catalog[32:64]
    load_count = struct.unpack_from("<H", boot_entry, 6)[0]
    boot_lba = struct.unpack_from("<I", boot_entry, 8)[0]
    if boot_entry[0] != 0x88 or load_count != 4:
        raise SystemExit("Expected a bootable 4-sector MINIX CD loader")
    iso_file.seek(boot_lba * 2048)
    if iso_file.read(2048) != cd_bootxx:
        raise SystemExit("El Torito loader differs from bootxx_cd9660")

if not any(partition_table[index + 4] for index in range(0, 64, 16)):
    raise SystemExit("Source image has no MINIX partition table")
with open(mbr_path, "r+b") as mbr_file:
    mbr_file.seek(446)
    mbr_file.write(partition_table)

print("Validated ISO-9660 and MINIX El Torito loader.")
PY

cp -- "$ISO" "$TEMP_DIR/girotron-minix-desktop-usb.img"
dd if="$TEMP_DIR/usb-mbr.bin" of="$TEMP_DIR/girotron-minix-desktop-usb.img" \
	bs=512 count=1 conv=notrunc status=none
dd if="$BOOTXX_USB" of="$TEMP_DIR/girotron-minix-desktop-usb.img" \
	bs=512 seek=1 count=4 conv=notrunc status=none

if [ "${GIROTRON_HDC_USB_PARTITION:-0}" = "1" ]; then
	python3 - "$TEMP_DIR/girotron-minix-desktop-usb.img" <<'PY'
import os
import struct
import sys

image = sys.argv[1]
sector_size = 512
alignment_sectors = 2048
hdc_sectors = 131072

with open(image, "r+b", buffering=0) as disk:
    mbr = bytearray(disk.read(sector_size))
    if len(mbr) != sector_size or mbr[510:512] != b"\x55\xaa":
        raise SystemExit("USB image has no valid MBR signature")

    partitions = []
    for index in range(4):
        offset = 446 + index * 16
        entry = mbr[offset:offset + 16]
        part_type = entry[4]
        start, size = struct.unpack_from("<II", entry, 8)
        if part_type == 0:
            if start != 0 or size != 0:
                raise SystemExit("Empty MBR entry contains nonzero geometry")
            continue
        if size == 0 or start + size > 0xFFFFFFFF:
            raise SystemExit("Existing MBR partition has invalid geometry")
        partitions.append((index, start, start + size))

    if not partitions or partitions[0][0] != 0:
        raise SystemExit("Expected the bootable MINIX partition in MBR entry 1")
    if any(index != 0 for index, _, _ in partitions):
        raise SystemExit("Refusing to overwrite an existing data partition")

    image_sectors = (os.fstat(disk.fileno()).st_size + sector_size - 1) // sector_size
    start_lba = ((image_sectors + alignment_sectors - 1) // alignment_sectors) * alignment_sectors
    end_lba = start_lba + hdc_sectors
    if end_lba > 0xFFFFFFFF:
        raise SystemExit("HDC partition exceeds MBR's 32-bit LBA limit")
    if any(start_lba < end and start < end_lba for _, start, end in partitions):
        raise SystemExit("HDC partition overlaps an existing MBR partition")

    entry = bytearray(16)
    entry[1:4] = b"\xfe\xff\xff"
    entry[4] = 0xDA
    entry[5:8] = b"\xfe\xff\xff"
    struct.pack_into("<II", entry, 8, start_lba, hdc_sectors)
    mbr[462:478] = entry
    disk.seek(0)
    disk.write(mbr)
    os.ftruncate(disk.fileno(), end_lba * sector_size)

print("Added unformatted 0xDA HDC partition: "
      f"LBA {start_lba}, {hdc_sectors} sectors")
PY
elif [ "${GIROTRON_HDC_USB_PARTITION:-0}" != "0" ]; then
	echo "GIROTRON_HDC_USB_PARTITION must be 0 or 1" >&2
	exit 1
fi

if [ "${GIROTRON_BOOTLOG_USB_PARTITION:-0}" = "1" ]; then
	python3 - "$TEMP_DIR/girotron-minix-desktop-usb.img" <<'PY'
import os
import struct
import sys

image = sys.argv[1]
sector_size = 512
alignment_sectors = 2048
log_sectors = 16384
log_type = 0xDB
marker = bytearray(sector_size)
marker[:8] = b"GTLGPRT1"
struct.pack_into("<II", marker, 8, 1, log_sectors)

with open(image, "r+b", buffering=0) as disk:
    mbr = bytearray(disk.read(sector_size))
    if len(mbr) != sector_size or mbr[510:512] != b"\x55\xaa":
        raise SystemExit("USB image has no valid MBR signature")

    partitions = []
    empty_entries = []
    for index in range(4):
        offset = 446 + index * 16
        entry = mbr[offset:offset + 16]
        part_type = entry[4]
        start, size = struct.unpack_from("<II", entry, 8)
        if part_type == 0:
            if start != 0 or size != 0:
                raise SystemExit("Empty MBR entry contains nonzero geometry")
            empty_entries.append(index)
            continue
        if size == 0 or start + size > 0xFFFFFFFF:
            raise SystemExit("Existing MBR partition has invalid geometry")
        if part_type == log_type:
            raise SystemExit("USB image already has a boot-log partition")
        partitions.append((index, start, start + size))

    if not partitions or partitions[0][0] != 0:
        raise SystemExit("Expected the bootable MINIX partition in MBR entry 1")
    if not empty_entries:
        raise SystemExit("No MBR entry remains for the boot-log partition")

    image_sectors = (os.fstat(disk.fileno()).st_size + sector_size - 1) // sector_size
    last_partition_end = max(end for _, _, end in partitions)
    start_lba = max(image_sectors, last_partition_end)
    start_lba = ((start_lba + alignment_sectors - 1) // alignment_sectors) * alignment_sectors
    end_lba = start_lba + log_sectors
    if end_lba > 0xFFFFFFFF:
        raise SystemExit("Boot-log partition exceeds MBR's 32-bit LBA limit")
    if any(start_lba < end and start < end_lba for _, start, end in partitions):
        raise SystemExit("Boot-log partition overlaps an existing partition")

    entry = bytearray(16)
    entry[1:4] = b"\xfe\xff\xff"
    entry[4] = log_type
    entry[5:8] = b"\xfe\xff\xff"
    struct.pack_into("<II", entry, 8, start_lba, log_sectors)
    offset = 446 + empty_entries[0] * 16
    mbr[offset:offset + 16] = entry
    disk.seek(0)
    disk.write(mbr)
    os.ftruncate(disk.fileno(), end_lba * sector_size)
    disk.seek(start_lba * sector_size)
    disk.write(marker)

print("Added dedicated 0xDB boot-log partition: "
      f"LBA {start_lba}, {log_sectors} sectors")
PY
elif [ "${GIROTRON_BOOTLOG_USB_PARTITION:-0}" != "0" ]; then
	echo "GIROTRON_BOOTLOG_USB_PARTITION must be 0 or 1" >&2
	exit 1
fi

mv -- "$TEMP_DIR/girotron-minix-desktop-usb.img" "$OUTPUT"
echo "USB BIOS image created: $OUTPUT"
sha256sum "$OUTPUT"
