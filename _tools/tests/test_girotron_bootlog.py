import importlib.util
import struct
import tempfile
import unittest
import zlib
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "girotron_bootlog.py"
SPEC = importlib.util.spec_from_file_location("girotron_bootlog", SCRIPT)
BOOTLOG = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BOOTLOG)


def write_slot(stream, partition_start, slot, generation, payload):
    slot_start = partition_start + 1 + slot * BOOTLOG.SLOT_SECTORS
    header = bytearray(BOOTLOG.SECTOR_SIZE)
    header[:8] = BOOTLOG.SLOT_MAGIC
    struct.pack_into(
        "<IIII",
        header,
        8,
        1,
        generation,
        len(payload),
        zlib.crc32(payload) & 0xFFFFFFFF,
    )
    stream.seek(slot_start * BOOTLOG.SECTOR_SIZE)
    stream.write(header)
    stream.seek((slot_start + 1) * BOOTLOG.SECTOR_SIZE)
    stream.write(payload)


class GiroTronBootlogTests(unittest.TestCase):
    def create_image(self, path):
        partition_start = 2048
        image_size = (
            partition_start + BOOTLOG.PARTITION_SECTORS
        ) * BOOTLOG.SECTOR_SIZE
        with path.open("wb") as stream:
            stream.truncate(image_size)
            mbr = bytearray(BOOTLOG.SECTOR_SIZE)
            entry = 446
            mbr[entry + 4] = BOOTLOG.PARTITION_TYPE
            struct.pack_into(
                "<II",
                mbr,
                entry + 8,
                partition_start,
                BOOTLOG.PARTITION_SECTORS,
            )
            mbr[510:512] = b"\x55\xaa"
            stream.seek(0)
            stream.write(mbr)

            marker = bytearray(BOOTLOG.SECTOR_SIZE)
            marker[:8] = BOOTLOG.PARTITION_MAGIC
            struct.pack_into(
                "<II", marker, 8, 1, BOOTLOG.PARTITION_SECTORS
            )
            stream.seek(partition_start * BOOTLOG.SECTOR_SIZE)
            stream.write(marker)
        return partition_start

    def test_extracts_newest_valid_log_slot(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "disk.img"
            partition_start = self.create_image(image)
            with image.open("r+b") as stream:
                write_slot(stream, partition_start, 0, 2, b"boot two\n")
                write_slot(stream, partition_start, 1, 3, b"boot three\n")
                found = BOOTLOG.find_partition(stream)
                slots = [
                    BOOTLOG.read_slot(stream, found, index)
                    for index in range(BOOTLOG.SLOT_COUNT)
                ]
            self.assertEqual(max(slots, key=lambda item: item[0]), (3, b"boot three\n"))

    def test_ignores_corrupt_newest_slot_and_keeps_previous_log(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "disk.img"
            partition_start = self.create_image(image)
            with image.open("r+b") as stream:
                write_slot(stream, partition_start, 0, 4, b"last good\n")
                write_slot(stream, partition_start, 1, 5, b"corrupt\n")
                payload_offset = (
                    partition_start + 1 + BOOTLOG.SLOT_SECTORS + 1
                ) * BOOTLOG.SECTOR_SIZE
                stream.seek(payload_offset)
                stream.write(b"X")
                found = BOOTLOG.find_partition(stream)
                slots = [
                    BOOTLOG.read_slot(stream, found, index)
                    for index in range(BOOTLOG.SLOT_COUNT)
                ]
            valid = [item for item in slots if item is not None]
            self.assertEqual(valid, [(4, b"last good\n")])

    def test_rejects_overlapping_or_unmarked_partition(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "disk.img"
            partition_start = self.create_image(image)
            with image.open("r+b") as stream:
                mbr = bytearray(stream.read(BOOTLOG.SECTOR_SIZE))
                second = 446 + 16
                mbr[second + 4] = 0x81
                struct.pack_into("<II", mbr, second + 8, partition_start, 8)
                stream.seek(0)
                stream.write(mbr)
                with self.assertRaisesRegex(ValueError, "overlapping"):
                    BOOTLOG.find_partition(stream)

            with image.open("r+b") as stream:
                mbr = bytearray(stream.read(BOOTLOG.SECTOR_SIZE))
                mbr[446 + 16 + 4] = 0
                mbr[446 + 16 + 8:446 + 16 + 16] = b"\0" * 8
                stream.seek(0)
                stream.write(mbr)
                stream.seek(partition_start * BOOTLOG.SECTOR_SIZE)
                stream.write(b"invalid!")
                with self.assertRaisesRegex(ValueError, "marker"):
                    BOOTLOG.find_partition(stream)


if __name__ == "__main__":
    unittest.main()
