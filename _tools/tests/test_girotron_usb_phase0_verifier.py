import importlib.util
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]


def load_script(name, module_name):
    spec = importlib.util.spec_from_file_location(module_name, TOOLS / name)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


DISK_BUILDER = load_script(
    "Create-GiroTron-USB-Test-Disk.py", "girotron_usb_test_disk"
)
VERIFIER = load_script(
    "Verify-GiroTron-USB-Phase0.py", "girotron_usb_phase0_verifier"
)


class GiroTronUSBPhase0VerifierTests(unittest.TestCase):
    def create_disks(self, directory):
        signed = directory / "signed.img"
        blank = directory / "blank.img"
        iso = directory / "system.iso"
        baseline = directory / "baseline.json"
        DISK_BUILDER.create_disk(signed, signed=True)
        DISK_BUILDER.create_disk(blank, signed=False)
        iso.write_bytes(b"test ISO")
        return iso, signed, blank, baseline

    def test_record_rejects_nonempty_write_target(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            directory = Path(temporary_directory)
            iso, signed, blank, baseline = self.create_disks(directory)
            test_sector = (
                DISK_BUILDER.PARTITION_START + 1
            ) * VERIFIER.SECTOR_SIZE
            with signed.open("r+b") as disk:
                disk.seek(test_sector)
                disk.write(b"X" * VERIFIER.SECTOR_SIZE)

            with self.assertRaisesRegex(ValueError, "must be empty"):
                VERIFIER.record_baseline(iso, signed, blank, baseline)

    def test_verify_requires_unchanged_blank_disk_and_init_evidence(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            directory = Path(temporary_directory)
            iso, signed, blank, baseline = self.create_disks(directory)
            serial_log = directory / "serial.log"
            VERIFIER.record_baseline(iso, signed, blank, baseline)

            test_sector = (
                DISK_BUILDER.PARTITION_START + 1
            ) * VERIFIER.SECTOR_SIZE
            with signed.open("r+b") as disk:
                disk.seek(test_sector)
                disk.write(VERIFIER.WRITE_PAYLOAD)

            serial_log.write_text(
                "USBD_ACTIVE: HCD, devman, USB server and URB scheduler initialized\n"
                "USB_REGISTER_DRIVER: endpoint=4 result=0\n"
                "USB_TEST: two USB storage nodes stable\n"
                "USB_TEST: signed 0xDB partition\n"
                "USB_TEST: READ_WRITE_OK\n",
                encoding="utf-8",
            )
            VERIFIER.verify_run(iso, signed, blank, baseline, serial_log)

            with blank.open("r+b") as disk:
                disk.seek(512)
                disk.write(b"X")
            with self.assertRaisesRegex(ValueError, "blank USB disk changed"):
                VERIFIER.verify_run(iso, signed, blank, baseline, serial_log)


if __name__ == "__main__":
    unittest.main()
