"""S60 (2026-12-27): a rede do HP presa em "A-LIGAR driver bcm5762 (2/5)".

A sonda do HP (27-12 09:19, imagem S59) mostrou o `inet` a nao subir (o
`service` morre no `getpwnam` com o EINVAL transitorio do VFS) e o `sh` do
netinit a desaparecer sem trap com o `/var/run/girotron-net.lock` na mao: o
`net_activate()` do desktop passou a recusar todos os `rede`.  As correccoes
(GT-S60) estao em `minix/releasetools/girotron-netinit.sh` e nos testes
`test_girotron_netinit.py`; aqui ficam o cartao de prova, o script da imagem e
o diario.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "_tools"
TMP = TOOLS / "tmp-s60"
PROVA = TMP / "prova.py"
IMG_SCRIPT = TOOLS / "tmp-s60-img.py"
NETDIAG = TOOLS / "tmp-s60-netdiag.py"
DIARIO = TOOLS / "S44-DIAGNOSTICO-REDE.md"
ENTREGAVEL = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
SHA_S60 = "09e123073f1543745f6d25aae5e3d05d7114d5dff476082538f8afeb97bf7192"
SHA_S59 = "8c29a8e7d818366c4722c434394b7913c91143eb37573b4b6fbb53319c076587"


class S60ProofTests(unittest.TestCase):
    def test_proof_card_exists(self):
        # regra do projeto: depois das correccoes ha' um cartao de prova com a
        # sonda e o ensaio (S60-rede-lock.png, gerado por tmp-s60/prova.py).
        png = TMP / "S60-rede-lock.png"
        self.assertTrue(png.exists(), png)
        self.assertGreater(png.stat().st_size, 20000)
        prova = PROVA.read_text(encoding="utf-8", errors="replace")
        self.assertIn("S60-rede-lock.png", prova)
        self.assertIn("guardiao", prova)
        self.assertIn("no passwd file entry for 'service'", prova)
        self.assertIn("internet=internet", prova)


class S60ImageTests(unittest.TestCase):
    def test_image_script_only_replaces_the_netinit(self):
        text = IMG_SCRIPT.read_text(encoding="utf-8", errors="replace")
        self.assertIn('"etc/girotron-netinit"', text)
        self.assertIn("img.s59-bak", text)
        # nao mexe no driver (o bcm5762 do S59 fica como esta')
        self.assertNotIn('"service/bcm5762"', text)

    def test_netdiag_and_runner_exist(self):
        self.assertTrue(NETDIAG.exists(), NETDIAG)
        text = NETDIAG.read_text(encoding="utf-8", errors="replace")
        self.assertIn("tmp-s60/final-s60.img", text)
        self.assertIn("S60 NETDIAG", text)
        self.assertTrue((TMP / "run-qemu.ps1").exists())

    def test_deliverable_is_the_s60_image(self):
        self.assertTrue(ENTREGAVEL.exists(), ENTREGAVEL)
        self.assertEqual(ENTREGAVEL.stat().st_size, 396361728)
        # (o backup `.img.s59-bak` foi substituido pelo `.img.s60-bak` do S61;
        # a verificacao do entregavel passou para test_girotron_s61_rede_driver)
        self.assertIn(SHA_S60, (ROOT / "_tools/S44-DIAGNOSTICO-REDE.md")
                      .read_text(encoding="utf-8", errors="replace"))


class S60DiarioTests(unittest.TestCase):
    def test_diario_has_the_s60_section(self):
        text = DIARIO.read_text(encoding="utf-8", errors="replace")
        self.assertIn("## 26. S60 (2026-12-27)", text)
        self.assertIn("no passwd file entry for 'service'", text)
        self.assertIn("A-LIGAR? netinit (pid", text)
        self.assertIn(SHA_S60, text)
        self.assertIn(SHA_S59, text)


if __name__ == "__main__":
    unittest.main()
