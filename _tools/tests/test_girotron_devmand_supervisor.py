"""Run the real supervisor on the host; never access hardware or services."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "minix/releasetools/girotron-devmand-run.sh"


class SupervisorTests(unittest.TestCase):
    def run_child(self, command):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "debug.log"
            status = Path(directory) / "devmand.status"
            env = dict(os.environ, GIROTRON_DEVMAND_LOG=str(log),
                       GIROTRON_DEVMAND_STATUS=str(status))
            result = subprocess.run(["sh", str(SCRIPT), *command],
                                    env=env, timeout=5, capture_output=True)
            return result.returncode, log.read_text(), status.read_text()

    def test_normal_exit(self):
        code, log, status = self.run_child(["sh", "-c", "echo startup; exit 0"])
        self.assertEqual(code, 0)
        self.assertIn("startup", log)
        self.assertIn("TERMINOU pid=", status)
        self.assertIn("exit=0", status)

    def test_failure_exit(self):
        code, log, status = self.run_child(["sh", "-c", "exit 23"])
        self.assertEqual(code, 23)
        self.assertIn("exit=23", log)
        self.assertIn("exit=23", status)

    def test_signal_exit(self):
        code, log, status = self.run_child(["sh", "-c", "kill -TERM $$"])
        self.assertGreater(code, 128)
        self.assertIn(f"exit={code}", status)

    def test_missing_executable(self):
        code, log, status = self.run_child(["/nonexistent/girotron-devmand"])
        self.assertEqual(code, 127)
        self.assertIn("exit=127", status)

    def test_verbose_is_optional_and_log_has_a_cap(self):
        """2026-12-20: no PC real o devmand-debug.log chegou a 41 MB em ~2 min
        (uma linha por evento). O MFS e' um servidor unico e essa escrita
        compete com a montagem das particoes do HD logo apos a interface."""
        source = SCRIPT.read_text()
        self.assertIn("GIROTRON_DEVMAND_VERBOSE", source)
        self.assertIn("devmand_verbose=${GIROTRON_DEVMAND_VERBOSE:-0}", source)
        self.assertIn('--verbose="$devmand_verbose"', source)
        self.assertNotIn("--verbose=1", source)
        self.assertIn("1048576", source)

    def test_log_rotates_above_one_mib(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "debug.log"
            status = Path(directory) / "devmand.status"
            log.write_bytes(b"x" * (1048576 + 10))
            env = dict(os.environ, GIROTRON_DEVMAND_LOG=str(log),
                       GIROTRON_DEVMAND_STATUS=str(status))
            result = subprocess.run(["sh", str(SCRIPT), "sh", "-c", "exit 0"],
                                    env=env, timeout=5, capture_output=True)
            self.assertEqual(result.returncode, 0)
            rotated = Path(directory) / "debug.log.1"
            self.assertTrue(rotated.exists())
            self.assertGreaterEqual(rotated.stat().st_size, 1048576)
            self.assertIn("devmand supervisor: starting", log.read_text())


if __name__ == "__main__":
    unittest.main()