import importlib.util
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "Run-GiroTron-QEMU-Image.py"
SPEC = importlib.util.spec_from_file_location("run_girotron_qemu", SCRIPT)
QEMU = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(QEMU)


class QemuStatusTests(unittest.TestCase):
    def test_running_qemu_is_not_stopped(self):
        self.assertFalse(QEMU.qemu_status_is_stopped(
            {"running": True, "status": "running"}))

    def test_paused_qemu_is_stopped(self):
        self.assertTrue(QEMU.qemu_status_is_stopped(
            {"running": False, "status": "paused"}))

    def test_missing_running_state_is_not_treated_as_running(self):
        self.assertTrue(QEMU.qemu_status_is_stopped({"status": "paused"}))


if __name__ == "__main__":
    unittest.main()
