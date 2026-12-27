#!/usr/bin/env python3
"""Create a dedicated 256 MiB QEMU disk with a 64 MiB HDC partition."""

import hashlib
import os
import struct
import sys
from pathlib import Path

SECTOR_SIZE = 512
DISK_SIZE = 256 * 1024 * 1024
DISK_SECTORS = DISK_SIZE // SECTOR_SIZE
PARTITION_START = 2048
PARTITION_SECTORS = 64 * 1024 * 1024 // SECTOR_SIZE
PARTITION_TYPE = 0xDA


def build_mbr() -> bytes:
    mbr = bytearray(SECTOR_SIZE)
    entry = 446
    mbr[entry] = 0
    mbr[entry + 1 : entry + 4] = b"\xFE\xFF\xFF"
    mbr[entry + 4] = PARTITION_TYPE
    mbr[entry + 5 : entry + 8] = b"\xFE\xFF\xFF"
    struct.pack_into("<II", mbr, entry + 8, PARTITION_START,
                     PARTITION_SECTORS)
    mbr[510:512] = b"\x55\xAA"
    return bytes(mbr)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> int:
    project_dir = Path(__file__).resolve().parent
    output = Path(sys.argv[1]) if len(sys.argv) > 1 else (
        project_dir / "_tools" / "test-results" / "girotron-hdc-ide-data.img"
    )
    output = output.resolve()
    if output.exists():
        raise SystemExit(f"Refusing to overwrite existing image: {output}")
    if PARTITION_START + PARTITION_SECTORS > DISK_SECTORS:
        raise SystemExit("HDC partition does not fit in the requested disk")

    output.parent.mkdir(parents=True, exist_ok=True)
    descriptor = os.open(output, os.O_CREAT | os.O_EXCL | os.O_RDWR, 0o600)
    try:
        os.ftruncate(descriptor, DISK_SIZE)
        if os.write(descriptor, build_mbr()) != SECTOR_SIZE:
            raise OSError("could not write complete MBR")
    except Exception:
        os.close(descriptor)
        output.unlink()
        raise
    else:
        os.close(descriptor)

    with output.open("rb") as file:
        mbr = file.read(SECTOR_SIZE)
    if mbr[510:512] != b"\x55\xAA":
        output.unlink()
        raise SystemExit("Generated MBR signature is invalid")
    entry = mbr[446:462]
    start, sectors = struct.unpack_from("<II", entry, 8)
    if (entry[4] != PARTITION_TYPE or start != PARTITION_START or
            sectors != PARTITION_SECTORS):
        output.unlink()
        raise SystemExit("Generated HDC partition entry is invalid")

    print(f"Created: {output}")
    print(f"Disk: {DISK_SIZE} bytes ({DISK_SECTORS} sectors)")
    print(f"0xDA partition: LBA {PARTITION_START}, {PARTITION_SECTORS} sectors")
    print(f"Free space after partition: "
          f"{DISK_SECTORS - PARTITION_START - PARTITION_SECTORS} sectors")
    print(f"SHA-256: {sha256(output)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
