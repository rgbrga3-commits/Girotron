#!/usr/bin/env python3
import argparse
import hashlib
import struct
from pathlib import Path

SECTOR_SIZE = 512
PARTITION_START = 2048
PARTITION_TYPE = 0xDB
PARTITION_SECTORS = 16384
PARTITION_MAGIC = b"GTLGPRT1"


def create_disk(path, signed):
    size = (PARTITION_START + PARTITION_SECTORS) * SECTOR_SIZE
    with path.open("xb") as disk:
        disk.truncate(size)
        mbr = bytearray(SECTOR_SIZE)
        if signed:
            entry = 446
            mbr[entry + 1:entry + 4] = b"\xfe\xff\xff"
            mbr[entry + 4] = PARTITION_TYPE
            mbr[entry + 5:entry + 8] = b"\xfe\xff\xff"
            struct.pack_into(
                "<II", mbr, entry + 8, PARTITION_START, PARTITION_SECTORS
            )
        mbr[510:512] = b"\x55\xaa"
        disk.seek(0)
        disk.write(mbr)

        if signed:
            marker = bytearray(SECTOR_SIZE)
            marker[:8] = PARTITION_MAGIC
            struct.pack_into(
                "<II", marker, 8, 1, PARTITION_SECTORS
            )
            disk.seek(PARTITION_START * SECTOR_SIZE)
            disk.write(marker)


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(
        description="Create separate disposable USB disks for the QEMU Phase 0 test."
    )
    parser.add_argument("--signed-output", required=True, type=Path)
    parser.add_argument("--blank-output", required=True, type=Path)
    args = parser.parse_args()

    signed_path = args.signed_output.resolve()
    blank_path = args.blank_output.resolve()
    if signed_path == blank_path:
        parser.error("signed and blank outputs must be different files")
    if signed_path.exists() or blank_path.exists():
        parser.error("refusing to overwrite an existing disposable disk image")

    signed_path.parent.mkdir(parents=True, exist_ok=True)
    blank_path.parent.mkdir(parents=True, exist_ok=True)
    create_disk(signed_path, signed=True)
    try:
        create_disk(blank_path, signed=False)
    except Exception:
        signed_path.unlink()
        raise

    print(
        f"signed-test-disk={signed_path} "
        f"size={signed_path.stat().st_size} sha256={sha256(signed_path)}"
    )
    print(
        f"blank-test-disk={blank_path} "
        f"size={blank_path.stat().st_size} sha256={sha256(blank_path)}"
    )


if __name__ == "__main__":
    main()
