import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path

SCRIPT = (
    Path(__file__).resolve().parents[1]
    / "Create-GiroTron-USB-Test-Disk.py"
)
SPEC = importlib.util.spec_from_file_location("usb_test_disk", SCRIPT)
USB_TEST_DISK = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(USB_TEST_DISK)


class GiroTronUSBTestDiskTests(unittest.TestCase):
    def test_creates_signed_partition_and_separate_blank_disk(self):
        with tempfile.TemporaryDirectory() as directory:
            signed = Path(directory) / "signed.img"
            blank = Path(directory) / "blank.img"
            USB_TEST_DISK.create_disk(signed, signed=True)
            USB_TEST_DISK.create_disk(blank, signed=False)

            with signed.open("rb") as disk:
                mbr = disk.read(USB_TEST_DISK.SECTOR_SIZE)
                self.assertEqual(mbr[510:512], b"\x55\xaa")
                self.assertEqual(mbr[450], USB_TEST_DISK.PARTITION_TYPE)
                start, size = struct.unpack_from("<II", mbr, 454)
                self.assertEqual(start, USB_TEST_DISK.PARTITION_START)
                self.assertEqual(size, USB_TEST_DISK.PARTITION_SECTORS)
                disk.seek(start * USB_TEST_DISK.SECTOR_SIZE)
                marker = disk.read(USB_TEST_DISK.SECTOR_SIZE)

            self.assertEqual(marker[:8], USB_TEST_DISK.PARTITION_MAGIC)
            self.assertEqual(struct.unpack_from("<II", marker, 8), (1, size))

            with blank.open("rb") as disk:
                mbr = disk.read(USB_TEST_DISK.SECTOR_SIZE)
            self.assertEqual(mbr[510:512], b"\x55\xaa")
            self.assertEqual(mbr[446:510], b"\0" * 64)


if __name__ == "__main__":
    unittest.main()
