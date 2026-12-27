"""Testa a escolha do driver de rede do /etc/girotron-netinit pelo inventario.

2026-12-21: o script deixou de usar um `awk` posicional sobre o /proc/pci (o
formato nunca casava) e passou a casar os IDs do /etc/girotron-net-pci com o
inventario guardado em /var/run/girotron-net-pci.log, sem distincao de
maiusculas (`grep -qi`: o procfs imprime "10EC:8168" e o ficheiro tem
"10ec:8168"). Este teste corre ESSE bloco do script, extraido tal e qual.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "minix/releasetools/girotron-netinit.sh"

START = "drv=\nwhile read -r pci_id pci_driver; do"
END = "done </etc/girotron-net-pci"


class PciSelectionTests(unittest.TestCase):
    def select(self, inventory):
        text = SOURCE.read_text()
        self.assertIn(START, text)
        program = text.split(START, 1)[1].split(END, 1)[0]
        program = "drv=\nwhile read -r pci_id pci_driver; do" + program + \
            "done </TABLE\necho \"$drv\"\n"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            table = root / "net-pci"
            log = root / "pci.log"
            table.write_text("8086:100e e1000\n10ec:8168 rtl8169\n"
                             "1af4:1000 virtio_net\n")
            log.write_text(inventory)
            script = root / "select.sh"
            script.write_text(program.replace("/var/run/girotron-net-pci.log",
                                              str(log))
                              .replace("</TABLE", "</" + str(table)))
            return subprocess.check_output(["sh", str(script)],
                                           text=True).strip()

    def test_realtek_not_first_binary_e1000(self):
        self.assertEqual(
            self.select("0.2.0 2/0/0 10EC:8168 Realtek\n"), "rtl8169")

    def test_intel(self):
        self.assertEqual(self.select("0.3.0 2/0/0 8086:100E Intel\n"), "e1000")

    def test_non_network_and_unsupported(self):
        self.assertEqual(self.select("0.3.0 c/3/30 8086:2934 USB\n"
                                     "0.4.0 2/0/0 1234:5678 unknown\n"), "")

    def test_virtio(self):
        self.assertEqual(self.select("0.3.0 2/0/0 1AF4:1000 Virtio\n"),
                         "virtio_net")


if __name__ == "__main__":
    unittest.main()