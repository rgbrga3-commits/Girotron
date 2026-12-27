#!/usr/bin/env python3
import argparse
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

SECTOR_SIZE = 512
PARTITION_TYPE = 0xDB
PARTITION_START_MIN = 2048
PARTITION_SECTORS = 16384
PARTITION_MAGIC = b"GTLGPRT1"
WRITE_PAYLOAD = b"G" * SECTOR_SIZE
FORMAT_VERSION = 1


def sha256_file(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def sha256_without_sector(path, sector):
    digest = hashlib.sha256()
    offset = sector * SECTOR_SIZE
    with path.open("rb") as stream:
        digest.update(stream.read(offset))
        stream.seek(offset + SECTOR_SIZE)
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def validate_signed_partition(path):
    with path.open("rb") as disk:
        mbr = disk.read(SECTOR_SIZE)
        if len(mbr) != SECTOR_SIZE or mbr[510:512] != b"\x55\xaa":
            raise ValueError(f"{path}: invalid MBR signature")

        entries = []
        for index in range(4):
            entry = 446 + index * 16
            partition_type = mbr[entry + 4]
            start, size = struct.unpack_from("<II", mbr, entry + 8)
            if partition_type == 0 and start == 0 and size == 0:
                continue
            if partition_type == 0 or size == 0:
                raise ValueError(f"{path}: malformed MBR entry {index + 1}")
            entries.append((partition_type, start, size))

        if len(entries) != 1 or entries[0][0] != PARTITION_TYPE:
            raise ValueError(f"{path}: expected exactly one 0xDB test partition")
        _, start, size = entries[0]
        if start < PARTITION_START_MIN or size != PARTITION_SECTORS:
            raise ValueError(f"{path}: unexpected signed partition geometry")
        if start + size > path.stat().st_size // SECTOR_SIZE:
            raise ValueError(f"{path}: signed partition extends beyond the disk")

        disk.seek(start * SECTOR_SIZE)
        marker = disk.read(SECTOR_SIZE)
        if len(marker) != SECTOR_SIZE:
            raise ValueError(f"{path}: short read of signed partition marker")
        version, sectors = struct.unpack_from("<II", marker, 8)
        if (marker[:8] != PARTITION_MAGIC or version != FORMAT_VERSION or
                sectors != PARTITION_SECTORS):
            raise ValueError(f"{path}: invalid signed partition marker")
    return start


def validate_blank_disk(path):
    with path.open("rb") as disk:
        mbr = disk.read(SECTOR_SIZE)
        if len(mbr) != SECTOR_SIZE or mbr[510:512] != b"\x55\xaa":
            raise ValueError(f"{path}: invalid blank-disk MBR signature")
        if any(mbr[446:510]):
            raise ValueError(f"{path}: blank disk contains partition entries")
        for chunk in iter(lambda: disk.read(1024 * 1024), b""):
            if any(chunk):
                raise ValueError(f"{path}: blank disk contains nonzero data")


def record_baseline(iso_path, disk_path, blank_disk_path, baseline_path):
    iso_path = iso_path.resolve()
    disk_path = disk_path.resolve()
    blank_disk_path = blank_disk_path.resolve()
    if len({iso_path, disk_path, blank_disk_path}) != 3:
        raise ValueError("ISO and USB test disk paths must be different")
    partition_start = validate_signed_partition(disk_path)
    test_sector = partition_start + 1
    with disk_path.open("rb") as disk:
        disk.seek(test_sector * SECTOR_SIZE)
        if disk.read(SECTOR_SIZE) != bytes(SECTOR_SIZE):
            raise ValueError("signed test sector must be empty before QEMU starts")
    validate_blank_disk(blank_disk_path)
    record = {
        "format": "girotron-usb-phase0-baseline",
        "version": 1,
        "iso": {
            "path": str(iso_path),
            "sha256": sha256_file(iso_path),
        },
        "signed_disk": {
            "path": str(disk_path),
            "sha256": sha256_file(disk_path),
            "outside_test_sector_sha256": sha256_without_sector(
                disk_path, test_sector
            ),
            "partition_start": partition_start,
            "test_sector": test_sector,
        },
        "blank_disk": {
            "path": str(blank_disk_path),
            "sha256": sha256_file(blank_disk_path),
        },
    }
    with baseline_path.open("x", encoding="utf-8") as output:
        json.dump(record, output, indent=2)
        output.write("\n")
    print(f"baseline={baseline_path.resolve()}")
    print(f"iso_sha256={record['iso']['sha256']}")
    print(f"signed_disk_before_sha256={record['signed_disk']['sha256']}")


def verify_run(iso_path, disk_path, blank_disk_path, baseline_path, serial_log):
    with baseline_path.open(encoding="utf-8") as source:
        record = json.load(source)
    if (record.get("format") != "girotron-usb-phase0-baseline" or
            record.get("version") != 1):
        raise ValueError("unrecognized test baseline")

    iso_path = iso_path.resolve()
    disk_path = disk_path.resolve()
    blank_disk_path = blank_disk_path.resolve()
    if str(iso_path) != record["iso"]["path"]:
        raise ValueError("boot ISO path differs from the recorded baseline")
    if str(disk_path) != record["signed_disk"]["path"]:
        raise ValueError("USB test disk path differs from the recorded baseline")
    if str(blank_disk_path) != record["blank_disk"]["path"]:
        raise ValueError("blank USB disk path differs from the recorded baseline")
    if sha256_file(iso_path) != record["iso"]["sha256"]:
        raise ValueError("boot ISO changed during the USB I/O test")
    if sha256_file(blank_disk_path) != record["blank_disk"]["sha256"]:
        raise ValueError("blank USB disk changed during the I/O test")
    if sha256_file(disk_path) == record["signed_disk"]["sha256"]:
        raise ValueError("signed disposable USB disk did not change")

    partition_start = validate_signed_partition(disk_path)
    expected_start = record["signed_disk"]["partition_start"]
    test_sector = record["signed_disk"]["test_sector"]
    if partition_start != expected_start or test_sector != partition_start + 1:
        raise ValueError("test-sector location differs from the baseline")
    if sha256_without_sector(disk_path, test_sector) != \
            record["signed_disk"]["outside_test_sector_sha256"]:
        raise ValueError("USB write changed bytes outside the signed test sector")
    with disk_path.open("rb") as disk:
        disk.seek(test_sector * SECTOR_SIZE)
        if disk.read(SECTOR_SIZE) != WRITE_PAYLOAD:
            raise ValueError("USB read-back sector does not match the test payload")

    log = serial_log.read_text(encoding="utf-8", errors="replace")
    required = (
        "USBD_ACTIVE: HCD, devman, USB server and URB scheduler initialized",
        "USB_TEST: two USB storage nodes stable",
        "USB_TEST: signed 0xDB partition",
        "USB_TEST: READ_WRITE_OK",
    )
    missing = [line for line in required if line not in log]
    if missing:
        raise ValueError(
            "serial log is missing acceptance evidence: " + ", ".join(missing)
        )
    registration_results = re.findall(
        r"USB_REGISTER_DRIVER: endpoint=\d+ result=(-?\d+)", log
    )
    if not registration_results:
        raise ValueError("serial log is missing numeric USB driver registration results")
    if not any(int(result) == 0 for result in registration_results):
        raise ValueError("serial log has no successful USB driver registration")

    print("READ_WRITE_OK: signed USB partition sector read back exactly")
    print("USB_STORAGE_INSTANCES: two USB storage block nodes were stable")
    print("BOOT_ISO_UNCHANGED: yes")
    print("BLANK_USB_DISK_UNCHANGED: yes")
    print("OUTSIDE_TEST_SECTOR_UNCHANGED: yes")
    print(f"boot_iso_sha256={sha256_file(iso_path)}")
    print(f"signed_disk_after_sha256={sha256_file(disk_path)}")
    print(f"serial_log={serial_log.resolve()}")


def main():
    parser = argparse.ArgumentParser(
        description="Record or verify isolated GiroTron USB phase-0 QEMU evidence."
    )
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--record", action="store_true")
    mode.add_argument("--verify", action="store_true")
    parser.add_argument("--iso", required=True, type=Path)
    parser.add_argument("--signed-disk", required=True, type=Path)
    parser.add_argument("--blank-disk", required=True, type=Path)
    parser.add_argument("--baseline", required=True, type=Path)
    parser.add_argument("--serial-log", type=Path)
    args = parser.parse_args()

    try:
        if args.record:
            record_baseline(
                args.iso, args.signed_disk, args.blank_disk, args.baseline
            )
        else:
            if args.serial_log is None:
                parser.error("--serial-log is required with --verify")
            verify_run(
                args.iso,
                args.signed_disk,
                args.blank_disk,
                args.baseline,
                args.serial_log,
            )
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f"phase0-verifier: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
