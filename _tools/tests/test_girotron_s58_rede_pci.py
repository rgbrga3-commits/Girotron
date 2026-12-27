#!/usr/bin/env python3
"""Testes S58 (2026-12-26): a placa de rede do HP nao chegava ao rtl8169.

Sonda do HP (26-12 10:24/10:25, imagem S57):
  - rtl8169: `probe: pci_first_dev sem dispositivo` + `DL_CONF -> ENXIO`;
  - e1000: `panic: sys_irqsetpolicy failed: -1`; virtio_net: `panic: No device
    found`;
  - o rasto do PCI nao tinha um unico vid:did nem o ACL (era `probe_bus_slot`
    x 1024 linhas).

Estes testes guardam os contratos do S58:
  - o servidor PCI grava `dev`/`acl`/`first_dev`/`reserve`/`complete_bridge` e
    deixa de gravar `probe_bus_slot`; `complete_bridges()` passa a VARRER o bus
    que numerou (ponte com Secondary Bus Number a 0);
  - o rtl8169 percorre os visiveis, filtra por vendor (10ec:*), trunca o rasto;
  - e1000/virtio_net respondem ENXIO em vez de panicar;
  - o system.conf.d/rtl8169 ganha `pci class 2/0;`;
  - o netinit tem `conta_sem_placa` (contagem por candidato, tirada ANTES do
    `service up`) e `rasto_pci`.
"""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
ROOT = TOOLS.parent
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
PCI_PATCH = TOOLS / "tmp-s58-pci-patch.py"
RTL_PATCH = TOOLS / "tmp-s58-rtl8169-patch.py"
NETDRV_PATCH = TOOLS / "tmp-s58-netdrv-patch.py"
IMG = TOOLS / "tmp-s58-img.py"

# copias pristinas (antes do S58) para aplicar os patches num directoria temp
PCI_ORIG = TOOLS / "tmp-s46/pci.c"
PCI_MAIN_ORIG = TOOLS / "tmp-s46/pci_main.c"
PCI_H_ORIG = TOOLS / "tmp-s46/pci.h"
RTL_ORIG = TOOLS / "tmp-s56/rtl8169-s56.c"


class S58PciServerTests(unittest.TestCase):
    def apply_patch(self):
        if not (PCI_ORIG.exists() and PCI_MAIN_ORIG.exists()
                and PCI_H_ORIG.exists()):
            self.skipTest("copias pristinas do pci ausentes (tmp-s46)")
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        base = Path(tmp.name) / "drivers/bus/pci"
        base.mkdir(parents=True)
        shutil.copy2(PCI_ORIG, base / "pci.c")
        shutil.copy2(PCI_MAIN_ORIG, base / "main.c")
        shutil.copy2(PCI_H_ORIG, base / "pci.h")
        r = subprocess.run([sys.executable, str(PCI_PATCH),
                            str(Path(tmp.name))],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return (base / "pci.c").read_text(encoding="utf-8", errors="replace"), \
            (base / "main.c").read_text(encoding="utf-8", errors="replace"), \
            (base / "pci.h").read_text(encoding="utf-8", errors="replace")

    def test_pci_trace_has_ids_acl_and_no_slot_noise(self):
        pci_c, main_c, pci_h = self.apply_patch()
        # rasto livre com os IDs
        self.assertIn("void pci_trace(const char *fmt, ...)", pci_c)
        self.assertIn('"dev %d %u.%u.%u %04x:%04x sub %04x:%04x "', pci_c)
        self.assertIn("cls %02x/%02x/%02x", pci_c)
        # o rasto por slot (4 buses x 256 linhas) sai
        self.assertNotIn('pci_init_trace("probe_bus_slot"', pci_c)
        # ACL e respostas ao driver
        self.assertIn('pci_trace("first_dev caller=%d acl=%d nrdev=%d nrcls=%d"',
                      main_c)
        self.assertIn('pci_trace("first_dev result=%d devind=%d"', main_c)
        self.assertIn('pci_trace("acl entry=%d label=%s endpoint=%d '
                      'nrdev=%d nrcls=%d"', main_c)
        self.assertIn('pci_trace("reserve caller=%d devind=%d result=%d"',
                      main_c)
        self.assertIn("void pci_trace(const char *fmt, ...);", pci_h)

    def test_complete_bridges_scans_the_bus_it_numbered(self):
        pci_c, _, _ = self.apply_patch()
        bloco = pci_c.split("static void complete_bridges()")[1] \
            .split("static void complete_bars()")[0]
        self.assertIn("pci_attr_w8(devind, PPB_SECBN, freebus);", bloco)
        self.assertIn("pci_attr_w16(devind, PCI_CR, pci_attr_r16(devind, "
                      "PCI_CR) |", bloco)
        self.assertIn("probe_bus(i);", bloco)
        self.assertIn("do_pcibridge(i);", bloco)
        # a ponte com Secondary Bus Number a 0 fica no rasto
        self.assertIn('pci_trace("bridge_bus0 dev=%d", devind);', pci_c)


class S58Rtl8169Tests(unittest.TestCase):
    def apply_patch(self):
        if not RTL_ORIG.exists():
            self.skipTest("copia S56 do rtl8169.c ausente")
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        src = Path(tmp.name) / "rtl8169.c"
        shutil.copy2(RTL_ORIG, src)
        r = subprocess.run([sys.executable, str(RTL_PATCH), str(src)],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return src

    def test_driver_filters_by_vendor_and_traces_visible_devices(self):
        src = self.apply_patch()
        text = src.read_text(encoding="utf-8", errors="replace")
        self.assertIn("static int rl_aceita(u16_t vid, u16_t did)", text)
        self.assertIn("if (vid == 0x10ec)", text)
        self.assertIn("return did != 0x8139;", text)
        self.assertIn("probe: visivel devind=%d %04x:%04x", text)
        self.assertIn("probe: sem placa Realtek suportada (ver visiveis)", text)
        # o marco do S56 que a sonda procura continua la
        self.assertIn("probe: pci_first_dev sem dispositivo", text)
        # rasto truncado no arranque de cada instancia (early-exit do netinit)
        self.assertIn("(void) unlink(RL_TRACE_PATH);", text)
        # 2.a passagem nao muda nada
        before = text
        r = subprocess.run([sys.executable, str(RTL_PATCH), str(src)],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0)
        self.assertIn("ja' tem GT-S58", r.stdout)
        self.assertEqual(before, src.read_text(encoding="utf-8",
                                               errors="replace"))


class S58NetDriversTests(unittest.TestCase):
    def test_e1000_answers_enxio_instead_of_panic(self):
        text = NETDRV_PATCH.read_text(encoding="utf-8", errors="replace")
        self.assertIn("SEM PLACA NAO SE CHAMA O e1000_init_hw", text)
        self.assertIn("if (!(e->status & E1000_DETECTED))", text)
        self.assertIn("sem placa Intel no PCI -> DL_CONF ENXIO", text)
        self.assertIn("reply_mess.m_netdrv_net_dl_conf.stat = ENXIO;", text)
        self.assertIn("if (vid != 0x8086)", text)

    def test_virtio_answers_enxio_instead_of_panic(self):
        text = NETDRV_PATCH.read_text(encoding="utf-8", errors="replace")
        self.assertIn("sem dispositivo NAO e' panic", text)
        self.assertIn("net_dev = NULL;", text)
        self.assertIn("if (net_dev == NULL) {", text)
        self.assertIn("reply.m_netdrv_net_dl_conf.stat = ENXIO;", text)
        self.assertIn("sem placa nao ha filas", text)


class S58NetinitTests(unittest.TestCase):
    def test_early_exit_when_driver_answers_enxio(self):
        source = NETINIT.read_text(encoding="utf-8", errors="replace")
        self.assertIn("conta_sem_placa()", source)
        self.assertIn("sp_cand=$1", source)
        self.assertIn('-e "$sp_cand.*ENXIO" -e "$sp_cand.*sem placa"', source)
        # a contagem e' tirada ANTES do service up, no tentar_candidato
        tentar = source.split("tentar_candidato()")[1].split("candidato_com")[0]
        self.assertIn('sp_antes=$(conta_sem_placa "$1")', tentar)
        self.assertLess(tentar.index("conta_sem_placa"),
                        tentar.index("try_driver"))
        self.assertIn('dl_conf_probe "$1" || return 1', tentar)
        # e o laco do hostaddr compara com essa contagem
        probe = source.split("dl_conf_probe()")[1].split("derrubar_driver()")[0]
        self.assertIn('conta_sem_placa "$probe_cand"', probe)
        self.assertIn("o driver $probe_cand respondeu ENXIO (sem placa) em",
                      probe)
        self.assertIn('kill -KILL "$probe_pid"', probe)

    def test_pci_trace_goes_to_the_end_of_the_net_log(self):
        source = NETINIT.read_text(encoding="utf-8", errors="replace")
        self.assertIn("rasto_pci()", source)
        self.assertIn("rasto_pci\n}", source)
        bloco = source.split("rasto_pci()")[1].split("rasto_driver()")[0]
        self.assertIn("-e 'cls 02/' -e 'cls 06/04'", bloco)
        self.assertIn("-e '^acl ' -e '^first_dev'", bloco)
        self.assertIn("/var/run/girotron-pci-init.log", bloco)

    def test_driver_down_has_four_seconds(self):
        source = NETINIT.read_text(encoding="utf-8", errors="replace")
        self.assertIn('bounded 4 /bin/service down "${1}_0"', source)
        self.assertNotIn('bounded 2 /bin/service down "${1}_0"', source)


class S58ImageTests(unittest.TestCase):
    def test_image_gives_rtl8169_a_class_acl(self):
        text = IMG.read_text(encoding="utf-8", errors="replace")
        self.assertIn("pci class       2/0;", text)
        self.assertIn("pci device      1737:1032;", text)
        for alvo in ("service/pci", "service/rtl8169", "service/e1000",
                     "service/virtio_net", "etc/girotron-netinit",
                     "etc/system.conf.d/rtl8169"):
            self.assertIn(alvo, text)
        # os binarios vem da arvore da imagem
        self.assertIn("/root/obj.i386-nonpae/minix/drivers", text)


if __name__ == "__main__":
    unittest.main()
