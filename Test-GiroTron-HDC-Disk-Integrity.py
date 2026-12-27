#!/usr/bin/env python3
"""Capture and verify hashes outside the HDC raw partition."""

import argparse
from datetime import datetime
import hashlib
import json
import struct
from pathlib import Path

SECTOR_SIZE = 512
EXPECTED_PARTITION_TYPE = 0xDA
EXPECTED_PARTITION_SECTORS = 64 * 1024 * 1024 // SECTOR_SIZE
MIN_PARTITION_START = 2048


def hash_range(file, first_sector: int, sector_count: int) -> str:
    file.seek(first_sector * SECTOR_SIZE)
    remaining = sector_count * SECTOR_SIZE
    digest = hashlib.sha256()
    while remaining:
        chunk = file.read(min(1024 * 1024, remaining))
        if not chunk:
            raise SystemExit("Unexpected end of image while hashing")
        digest.update(chunk)
        remaining -= len(chunk)
    return digest.hexdigest()


def hash_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as image:
        while True:
            chunk = image.read(1024 * 1024)
            if not chunk:
                break
            digest.update(chunk)
    return digest.hexdigest()


def inspect_image(path: Path) -> dict:
    size = path.stat().st_size
    if size == 0 or size % SECTOR_SIZE:
        raise SystemExit("Image size must be a nonzero multiple of 512 bytes")
    disk_sectors = size // SECTOR_SIZE
    with path.open("rb") as image:
        mbr = image.read(SECTOR_SIZE)
        if len(mbr) != SECTOR_SIZE or mbr[510:512] != b"\x55\xAA":
            raise SystemExit("Image has an invalid MBR signature")

        entries = []
        hdc_entries = []
        for index in range(4):
            entry = mbr[446 + index * 16 : 462 + index * 16]
            start, sectors = struct.unpack_from("<II", entry, 8)
            if entry[4] == 0 or sectors == 0:
                continue
            if start > disk_sectors or sectors > disk_sectors - start:
                raise SystemExit(f"MBR entry {index + 1} exceeds the image")
            current = {
                "index": index,
                "type": entry[4],
                "start_lba": start,
                "sectors": sectors,
            }
            entries.append(current)
            if entry[4] == EXPECTED_PARTITION_TYPE:
                hdc_entries.append(current)

        if len(hdc_entries) != 1:
            raise SystemExit("Expected exactly one MBR partition of type 0xDA")
        partition = hdc_entries[0]
        if partition["start_lba"] < MIN_PARTITION_START:
            raise SystemExit("The 0xDA partition starts before LBA 2048")
        if partition["sectors"] != EXPECTED_PARTITION_SECTORS:
            raise SystemExit("The 0xDA partition is not exactly 64 MiB")
        end_lba = partition["start_lba"] + partition["sectors"]
        for entry in entries:
            if entry is partition:
                continue
            other_end = entry["start_lba"] + entry["sectors"]
            if (entry["start_lba"] < end_lba and
                    partition["start_lba"] < other_end):
                raise SystemExit("The 0xDA partition overlaps another MBR entry")

        outside = {
            "mbr_sector_0": hash_range(image, 0, 1),
            "before_partition": hash_range(
                image, 1, partition["start_lba"] - 1
            ),
            "after_partition": hash_range(
                image, end_lba, disk_sectors - end_lba
            ),
        }
        return {
            "image_size": size,
            "disk_sectors": disk_sectors,
            "partition": partition,
            "outside_sha256": outside,
            "partition_sha256": hash_range(
                image, partition["start_lba"], partition["sectors"]
            ),
        }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=("capture", "verify"))
    parser.add_argument("image", type=Path)
    parser.add_argument("baseline", type=Path)
    arguments = parser.parse_args()

    current = inspect_image(arguments.image)
    current["image_file_sha256"] = hash_file(arguments.image)
    current["verified_at"] = datetime.now().astimezone().isoformat(
        timespec="seconds"
    )
    print(f"IMAGE_FILE_SHA256: {current['image_file_sha256']}")
    print(f"VERIFIED_AT: {current['verified_at']}")

    if arguments.action == "capture":
        if arguments.baseline.exists():
            raise SystemExit(
                f"Refusing to overwrite baseline: {arguments.baseline}"
            )
        arguments.baseline.write_text(
            json.dumps(current, indent=2) + "\n", encoding="utf-8"
        )
        print(f"Captured baseline: {arguments.baseline}")
        print(f"MBR SHA-256: {current['outside_sha256']['mbr_sector_0']}")
        print(
            "BEFORE_PARTITION_SHA256: "
            f"before={current['outside_sha256']['before_partition']} "
        )
        print(
            "AFTER_PARTITION_SHA256: "
            f"after={current['outside_sha256']['after_partition']}"
        )
        print(f"Partition SHA-256: {current['partition_sha256']}")
        return 0

    if not arguments.baseline.is_file():
        raise SystemExit(f"Baseline not found: {arguments.baseline}")
    baseline = json.loads(arguments.baseline.read_text(encoding="utf-8"))
    baseline_outside = baseline["outside_sha256"]
    current_outside = current["outside_sha256"]
    mbr_unchanged = (
        current_outside["mbr_sector_0"] ==
        baseline_outside["mbr_sector_0"]
    )
    outside_regions_unchanged = (
        current_outside["before_partition"] ==
        baseline_outside["before_partition"] and
        current_outside["after_partition"] ==
        baseline_outside["after_partition"]
    )
    print(
        "SECTOR0_UNCHANGED: "
        f"{'yes' if mbr_unchanged else 'NO'} "
        f"sha256={current_outside['mbr_sector_0']}"
    )
    print(
        "OUTSIDE_2048_133119_UNCHANGED: "
        f"{'yes' if outside_regions_unchanged else 'NO'} "
        "checked=LBA0,LBA1-2047,LBA133120-end"
    )
    print(
        "BEFORE_PARTITION_SHA256: "
        f"{current_outside['before_partition']}"
    )
    print(
        "AFTER_PARTITION_SHA256: "
        f"{current_outside['after_partition']}"
    )
    if current["partition"] != baseline["partition"]:
        raise SystemExit("The MBR 0xDA partition entry changed")
    if not mbr_unchanged or not outside_regions_unchanged:
        raise SystemExit("Data outside the 0xDA partition changed")
    if current["partition_sha256"] == baseline["partition_sha256"]:
        raise SystemExit("No writes were observed in the 0xDA partition")
    print("HDC_DISK_INTEGRITY_OK: MBR and all outside-region hashes unchanged")
    print(f"MBR SHA-256: {current['outside_sha256']['mbr_sector_0']}")
    print(
        "BEFORE_PARTITION_SHA256: "
        f"{current['outside_sha256']['before_partition']}"
    )
    print(
        "AFTER_PARTITION_SHA256: "
        f"{current['outside_sha256']['after_partition']}"
    )
    print(f"Partition SHA-256: {current['partition_sha256']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
