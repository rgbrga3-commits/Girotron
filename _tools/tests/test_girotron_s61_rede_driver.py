"""S61 (2026-12-27): o bcm5762 NUNCA correu no HP -- o `service` saiu com 0.

A sonda do HP (27-12 11:16, imagem S60) mostrou `driver=bcm5762 anunciou-se
(exit=0)` com `parse error` na saida do `service` e o `/tmp/girotron-bounded.902`
a ser um DIRECTORIO: o rasto do bcm5762 ficou vazio e o servidor PCI nao tem
ACL do `bcm5762_0`.  As correccoes (GT-S61) estao em
`minix/releasetools/girotron-netinit.sh` e nos testes
`test_girotron_netinit.py`; aqui ficam o cartao de prova, o script da imagem,
o ensaio e o diario.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "_tools"
TMP = TOOLS / "tmp-s61"
PROVA = TMP / "prova.py"
IMG_SCRIPT = TOOLS / "tmp-s61-img.py"
NETDIAG = TOOLS / "tmp-s61-netdiag.py"
DIARIO = TOOLS / "S44-DIAGNOSTICO-REDE.md"
ENTREGAVEL = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
SHA_S61 = "0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119"
SHA_S60 = "09e123073f1543745f6d25aae5e3d05d7114d5dff476082538f8afeb97bf7192"


class S61ProofTests(unittest.TestCase):
    def test_proof_card_exists(self):
        # regra do projeto: depois das correccoes ha' um cartao de prova com a
        # sonda e o ensaio (S61-driver-verificado.png, gerado por prova.py).
        png = TMP / "S61-driver-verificado.png"
        self.assertTrue(png.exists(), png)
        self.assertGreater(png.stat().st_size, 20000)
        prova = PROVA.read_text(encoding="utf-8", errors="replace")
        self.assertIn("S61-driver-verificado.png", prova)
        self.assertIn("parse error at ''", prova)
        self.assertIn("bounded.902", prova)
        self.assertIn("internet=internet", prova)
        self.assertIn(SHA_S61, prova)


class S61ImageTests(unittest.TestCase):
    def test_image_script_only_replaces_the_netinit(self):
        text = IMG_SCRIPT.read_text(encoding="utf-8", errors="replace")
        self.assertIn('"etc/girotron-netinit"', text)
        self.assertIn("img.s60-bak", text)
        # nao mexe no driver (o bcm5762 do S59 fica como esta')
        self.assertNotIn('"service/bcm5762"', text)

    def test_netdiag_and_runner_exist(self):
        self.assertTrue(NETDIAG.exists(), NETDIAG)
        text = NETDIAG.read_text(encoding="utf-8", errors="replace")
        self.assertIn("tmp-s61/final-s61.img", text)
        self.assertIn("S61 NETDIAG", text)
        self.assertIn("/etc/system.conf.d", text)
        self.assertTrue((TMP / "run-qemu.ps1").exists())

    def test_deliverable_is_the_s61_image(self):
        self.assertTrue(ENTREGAVEL.exists(), ENTREGAVEL)
        self.assertEqual(ENTREGAVEL.stat().st_size, 396361728)
        backup = ENTREGAVEL.with_suffix(".img.s60-bak")
        self.assertTrue(backup.exists(), backup)

    def test_ensaio_serial_has_the_s61_pass(self):
        ser = TMP / "qwin-s61" / "ser.txt"
        if not ser.exists():
            self.skipTest("ensaio qwin-s61 ainda nao correu")
        text = ser.read_text(encoding="latin-1", errors="replace")
        self.assertIn("===== S61 NETDIAG", text)
        self.assertIn("driver=e1000 VALIDADO (DL_CONF ok)", text)
        self.assertIn("CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet",
                      text)
        self.assertIn("ping gw rc=0", text)
        self.assertIn("ping publico rc=0", text)
        self.assertIn("rasto de bcm5762 (/var/run/girotron-bcm5762.log):",
                      text)
        self.assertIn("acl entry=2 label=bcm5762_0", text)


class S61DiarioTests(unittest.TestCase):
    def test_diario_has_the_s61_section(self):
        text = DIARIO.read_text(encoding="utf-8", errors="replace")
        self.assertIn("## 27. S61 (2026-12-27)", text)
        self.assertIn('parse error at \'\'', text)
        self.assertIn("is a directory", text)
        self.assertIn("service_falou_no_log", text)
        self.assertIn("driver_tem_rasto", text)
        self.assertIn(SHA_S61, text)
        self.assertIn(SHA_S60, text)


if __name__ == "__main__":
    unittest.main()
