#!/usr/bin/env python3
import argparse
import struct
import sys
import zlib
from pathlib import Path

SECTOR_SIZE = 512
PARTITION_TYPE = 0xDB
PARTITION_SECTORS = 16384
PARTITION_MAGIC = b"GTLGPRT1"
SLOT_MAGIC = b"GTLGSLT1"
SLOT_COUNT = 2
SLOT_SECTORS = PARTITION_SECTORS // SLOT_COUNT
MAX_PAYLOAD = SLOT_SECTORS * SECTOR_SIZE - SECTOR_SIZE


def read_at(stream, offset, length):
    stream.seek(offset)
    data = stream.read(length)
    if len(data) != length:
        raise ValueError(f"short read at byte offset {offset}")
    return data


def find_partition(stream):
    mbr = read_at(stream, 0, SECTOR_SIZE)
    if mbr[510:512] != b"\x55\xaa":
        raise ValueError("disk has no valid MBR signature")

    partitions = []
    log_partitions = []
    for index in range(4):
        offset = 446 + index * 16
        part_type = mbr[offset + 4]
        start, size = struct.unpack_from("<II", mbr, offset + 8)
        if part_type == 0 and start == 0 and size == 0:
            continue
        if part_type == 0 or size == 0:
            raise ValueError(f"invalid MBR entry {index + 1}")
        partitions.append((start, start + size))
        if part_type == PARTITION_TYPE:
            log_partitions.append((start, size))

    for index, (start, end) in enumerate(partitions):
        for other_start, other_end in partitions[index + 1:]:
            if start < other_end and other_start < end:
                raise ValueError("overlapping MBR partitions")
    if len(log_partitions) != 1:
        raise ValueError(f"expected one 0xDB log partition, found {len(log_partitions)}")
    start, size = log_partitions[0]
    if start < 2048 or size != PARTITION_SECTORS:
        raise ValueError("unexpected log partition geometry")
    marker = read_at(stream, start * SECTOR_SIZE, SECTOR_SIZE)
    version, sectors = struct.unpack_from("<II", marker, 8)
    if marker[:8] != PARTITION_MAGIC or version != 1 or sectors != size:
        raise ValueError("GiroTron log partition marker is invalid")
    return start


def read_slot(stream, partition_start, slot):
    slot_start = partition_start + 1 + slot * SLOT_SECTORS
    header = read_at(stream, slot_start * SECTOR_SIZE, SECTOR_SIZE)
    if header[:8] != SLOT_MAGIC:
        return None
    version, generation, length, expected_crc = struct.unpack_from(
        "<IIII", header, 8
    )
    if version != 1 or generation == 0 or length > MAX_PAYLOAD:
        return None
    payload = read_at(stream, (slot_start + 1) * SECTOR_SIZE, length)
    if zlib.crc32(payload) & 0xFFFFFFFF != expected_crc:
        return None
    return generation, payload


def open_source(args):
    if args.physical_drive is not None:
        if sys.platform != "win32":
            raise ValueError("--physical-drive is only available on Windows")
        return open(rf"\\.\PhysicalDrive{args.physical_drive}", "rb", buffering=0)
    return open(Path(args.image), "rb")


def main():
    parser = argparse.ArgumentParser(
        description="Read the GiroTron raw boot log without mounting or modifying the disk."
    )
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--image", help="disk image path")
    source.add_argument("--physical-drive", type=int, help="Windows PhysicalDrive number")
    parser.add_argument("--output", help="write the extracted UTF-8 log to this file")
    args = parser.parse_args()

    try:
        with open_source(args) as stream:
            partition_start = find_partition(stream)
            slots = [
                read_slot(stream, partition_start, index)
                for index in range(SLOT_COUNT)
            ]
        valid_slots = [entry for entry in slots if entry is not None]
        if not valid_slots:
            raise ValueError("no valid persisted boot log was found")
        generation, payload = max(valid_slots, key=lambda entry: entry[0])
        text = payload.decode("utf-8", errors="replace")
        if args.output:
            Path(args.output).write_text(text, encoding="utf-8")
            print(f"Extracted generation {generation} to {args.output}")
        else:
            print(f"Generation {generation}")
            sys.stdout.write(text)
    except (OSError, ValueError) as error:
        print(f"girotron_bootlog: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
