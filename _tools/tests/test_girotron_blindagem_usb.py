"""Blindagem USB (S45, 2026-12-23): o rc.local nao pode arrancar o usbd/devmand
antes de o disco interno dar veredicto.

Contexto (USB-ERROS-E-RESOLUCOES.md sec. 40 e 47): no OHCI o pendrive leva ~50 s
por operacao e o VFS do MINIX 3.3 e' um servidor unico; com o usbd a enumerar o
pendrive ao mesmo tempo que o at_wini/ahci tomam o disco, a montagem das
particoes do HD ficava a espera.

So' inspeccao de texto: o rc.local e' um script de init do MINIX e nao corre
aqui.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "minix/releasetools/girotron-15b-rc.local"

BLINDAGEM = 'boot_status "GiroTron: blindagem USB:'
USBD = 'boot_status "GiroTron: ensuring USB device manager is available"'


class BlindagemUsbTests(unittest.TestCase):
    def setUp(self):
        self.source = SOURCE.read_text()

    def test_usbd_comes_after_the_disk_verdict(self):
        """O bloco da blindagem tem de estar ANTES do arranque do devmand."""
        self.assertIn(BLINDAGEM, self.source)
        self.assertIn(USBD, self.source)
        self.assertLess(self.source.index(BLINDAGEM),
                        self.source.index(USBD))

    def test_gate_looks_at_the_hdc_verdict(self):
        """O gate espera pelo veredicto final do HDC (o mesmo que o desktop
        le em eolite_rc_disk_verdict)."""
        self.assertIn("/var/run/girotron-hdc-boot.status", self.source)
        self.assertIn(
            "ativo|desativado*|indisponivel*|tempo\\ esgotado*) break ;;",
            self.source)
        self.assertIn("while [ \"$usb_gate_attempt\" -lt 90 ]; do", self.source)

    def test_gate_has_the_documented_exceptions(self):
        """Ficam de fora: teste isolado de USB, o varrimento a pedido
        (girotron_boot_usb_probe=yes) e um HDC USB explicito."""
        self.assertIn(
            "if [ ! -f /etc/girotron-usb-io-test ] &&\n"
            "                [ \"$girotron_boot_usb_probe\" != \"yes\" ]; then",
            self.source)
        self.assertIn("usb_gate_hdc_device=$(/bin/sysenv girotron_hdc_raw_device \\",
                      self.source)
        self.assertIn("            /dev/usb_disk*) ;;\n", self.source)

    def test_auto_usb0_is_the_internal_disk(self):
        """Regressao do sec. 47: auto-usb0 e' o /dev/c0d0. O case do worker do
        boot-log ainda o tratava como HDC USB e saltava a espera pelo HDC."""
        self.assertIn("        if [ \"$hdc_device\" = \"auto-usb0\" ]; then\n"
                      "            hdc_device=/dev/c0d0\n        fi",
                      self.source)
        self.assertNotIn("/dev/usb_disk*|auto-usb0)", self.source)

    def test_no_usb_scan_before_desktop_still_lines(self):
        """A politica de 2026-12-12 (sem varrimento USB no arranque) tem de
        continuar de pe: o varrimento de 300 s e o worker de 20 x 90 s ficam
        atras de girotron_boot_usb_probe=yes."""
        self.assertIn(
            "if [ \"$girotron_boot_usb_probe\" != \"yes\" ]; then\n"
            "                write_component_status usb \\\n"
            "                    \"sem varrimento no arranque (lista a pedido no Eolita)\"",
            self.source)
        self.assertIn(
            "if [ -f /etc/girotron-bootlog ] &&\n"
            "                [ \"$girotron_boot_usb_probe\" = \"yes\" ]; then",
            self.source)

    def test_no_cr_bytes(self):
        self.assertEqual(SOURCE.read_bytes().count(b"\r"), 0)


if __name__ == "__main__":
    unittest.main()
