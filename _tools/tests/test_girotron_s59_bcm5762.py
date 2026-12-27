#!/usr/bin/env python3
"""Testes S59 (2026-12-26): driver Broadcom BCM5762 para o HP.

Sonda do HP (26-12 14:32/14:34, imagem S58):

    dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00
    rtl8169: probe: visivel devind=27 14e4:1687
    rtl8169: probe: sem placa Realtek suportada (ver visiveis)
    rtl8169: DL_CONF -> ENXIO (re_seen=0)

14e4:1687 = Broadcom BCM5762.  Nao ha driver Broadcom no MINIX, por isso o
S59 traz um driver novo (service/bcm5762): nucleo tg3 do iPXE + ligacao
libnetdriver, com o ASIC 5762 tratado como no tg3 da Linux 6.6.

Estes testes guardam esses contratos:
  - o adapt (tmp-s59-adapt.py) acrescenta ASIC_REV_5762, o ID 0x1687, o
    GEN2_PRODID_ASICREV e o 57765_PLUS;
  - a cauda do tg3.h tem o PHY 0x85803780 (BCM5762) e o struct tg3 do MINIX;
  - o bcm5762.c fixa o pm_cap (senao o tg3 limpa IO|MEM no PCI_COMMAND),
    responde ENXIO quando o init falha e grava o rasto em /var/run;
  - o system.conf.d/bcm5762 tem `pci device 14e4:1687;` + `pci class 2/0;`;
  - o netinit tem o bcm5762 na lista cega, no rasto e na contagem ENXIO;
  - a imagem (tmp-s59-img.py) poem service/bcm5762 e etc/system.conf.d/bcm5762.
"""
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
ROOT = TOOLS.parent
ADAPT = TOOLS / "tmp-s59-adapt.py"
IMG = TOOLS / "tmp-s59-img.py"
SRC = TOOLS / "tmp-s59/src/bcm5762"
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"


def glue():
    """o bcm5762.c montado (bcm5762_a.c .. bcm5762_g.c)"""
    return "".join((SRC / ("bcm5762_%s.c" % p)).read_text(encoding="utf-8",
                                                          errors="replace")
                   for p in ("a", "b", "c", "d", "e", "f", "g"))


class S59Tg3CoreTests(unittest.TestCase):
    def test_adapt_knows_the_5762(self):
        text = ADAPT.read_text(encoding="utf-8", errors="replace")
        self.assertIn("TG3PCI_DEVICE_TIGON3_5762\\t 0x1687", text)
        self.assertIn("ASIC_REV_5762\\t\\t\\t 0x5762", text)
        self.assertIn("TG3PCI_DEVICE_TIGON3_5762)", text)
        self.assertIn("TG3PCI_GEN2_PRODID_ASICREV", text)
        self.assertIn("static void __tg3_set_rx_mode(struct tg3 *dev)", text)

    def test_tail_has_the_5762_phy_and_the_minix_struct(self):
        tail = (SRC / "tg3_tail_b.h").read_text(encoding="utf-8",
                                                errors="replace")
        self.assertIn("#define TG3_PHY_ID_BCM5762		0x85803780", tail)
        self.assertIn("(X) == TG3_PHY_ID_BCM5762", tail)
        self.assertIn("struct bcm_pci			*pdev;", tail)
        self.assertIn("struct bcm_softc		*dev;", tail)
        self.assertIn("struct bcm_dma			*dma;", tail)
        tailc = (SRC / "tg3_tail_c.h").read_text(encoding="utf-8",
                                                 errors="replace")
        self.assertIn("int tg3_init_rings(struct tg3 *tp);", tailc)

    def test_mii_shim_has_the_mii_constants(self):
        mii = (SRC / "mii_shim.h").read_text(encoding="utf-8",
                                             errors="replace")
        for nome in ("MII_BMCR", "MII_BMSR", "MII_CTRL1000", "MII_STAT1000",
                     "BMCR_ANENABLE", "BMSR_LSTATUS", "ADVERTISE_PAUSE_CAP",
                     "LPA_1000FULL"):
            self.assertIn(nome, mii)


class S59DriverGlueTests(unittest.TestCase):
    def test_trace_and_enxio(self):
        text = glue()
        self.assertIn("/var/run/girotron-bcm5762.log", text)
        self.assertIn("sem placa (seen=%d) -> DL_CONF ENXIO", text)
        self.assertIn("sem placa (hw init=%d) -> DL_CONF ENXIO", text)
        self.assertIn('bcm_num("DL_CONF -> ENXIO (hw init=%d)"', text)

    def test_trace_also_goes_to_printf_and_tmp(self):
        # qwin-s59e: o open("/var/run/...") foi RECUSADO e o /var/log/messages
        # ficou sem rasto.  Agora cada marco vai sempre para o printf (que a
        # sonda le) e, se o /var/run falhar, o driver tenta /tmp e diz o errno.
        text = glue()
        self.assertIn('#define BCM_TRACE_ALT\t"/tmp/girotron-bcm5762.log"', text)
        self.assertLess(text.index('printf("%s", buf);'),
                        text.index("fd = open(BCM_TRACE_PATH"))
        self.assertIn("rasto: open %s falhou (errno=%d uid=%d)", text)
        self.assertIn("(void) unlink(BCM_TRACE_ALT);", text)

    def test_trace_line_is_nul_terminated(self):
        # qwin-s59f: depois de `buf[n++] = '\n'` a linha ficava SEM NUL (o \n
        # caia por cima do NUL do vsnprintf) e o printf("%s", buf) deitou fora
        # lixo da pilha ("Høÿïù8...bcm5762: init: buffers prontos").
        text = glue()
        trecho = text.split("void bcm_num(const char *fmt, ...)")[1]
        self.assertIn("buf[n] = '\\0';", trecho)
        self.assertLess(trecho.index("buf[n++] = '\\n';"),
                        trecho.index('printf("%s", buf);'))
        self.assertLess(trecho.index("buf[n] = '\\0';"),
                        trecho.index('printf("%s", buf);'))

    def test_pm_cap_is_set_before_the_tg3(self):
        # sem pm_cap o tg3 escreve no PCI_COMMAND (offset 4) e limpa IO|MEM
        text = glue()
        self.assertIn("tp->pm_cap = bcm_find_cap(tp->pdev, 0x01)", text)
        self.assertIn("limpava IO|MEM", text)
        self.assertLess(text.index("tp->pm_cap = bcm_find_cap"),
                        text.index("tg3_get_invariants(tp)"))

    def test_probe_accepts_only_the_bcm5762(self):
        text = glue()
        self.assertIn("#define BCM_VENDOR	0x14e4", text)
        self.assertIn("#define BCM_DEV_5762	0x1687", text)
        self.assertIn("probe: visivel devind=%d %04x:%04x", text)
        self.assertIn("probe: sem Broadcom BCM5762 (ver visiveis)", text)

    def test_rings_and_rx_prod_post(self):
        text = glue()
        self.assertIn("int tg3_init_rings(struct tg3 *tp)", text)
        self.assertIn("static void bcm_post_rx(bcm_t *rep)", text)
        self.assertIn("TG3_RX_STD_PROD_IDX_REG", text)
        self.assertIn("TG3_DEF_RX_RING_PENDING", text)

    def test_tx_pads_to_60_and_marks_end(self):
        text = glue()
        self.assertIn("if (size < 60) {", text)
        self.assertIn("TXD_FLAG_END", text)
        self.assertIn("tp->write32_tx_mbox(tp, tp->prodmbox, entry);", text)

    def test_irq_ack_and_rearm(self):
        text = glue()
        self.assertIn("tp->write32_mbox(tp, tp->int_mbox, 0x00000001)", text)
        self.assertIn("tp->write32_mbox(tp, tp->int_mbox, tp->last_tag << 24)",
                      text)

    def test_conf_has_the_hp_id_and_the_class(self):
        conf = (SRC / "bcm5762.conf").read_text(encoding="utf-8",
                                                errors="replace")
        self.assertIn("pci device      14e4:1687;", conf)
        self.assertIn("pci class       2/0;", conf)
        self.assertIn("service bcm5762", conf)


class S59NetinitTests(unittest.TestCase):
    def test_bcm5762_is_a_candidate(self):
        source = NETINIT.read_text(encoding="utf-8", errors="replace")
        self.assertIn("for cand in rtl8169 bcm5762 e1000 rtl8139 virtio_net;",
                      source)
        self.assertIn("e1000|virtio_net|rtl8169|rtl8139|bcm5762) ;;", source)

    def test_bcm5762_has_its_own_enxio_count(self):
        source = NETINIT.read_text(encoding="utf-8", errors="replace")
        bloco = source.split("conta_sem_placa()")[1].split("dl_conf_probe()")[0]
        self.assertIn('[ "$sp_cand" = bcm5762 ]', bloco)
        self.assertIn("/var/run/girotron-bcm5762.log", bloco)

    def test_bcm5762_trace_is_dumped(self):
        source = NETINIT.read_text(encoding="utf-8", errors="replace")
        bloco = source.split("rasto_driver()")[1].split("rasto_pci")[0]
        self.assertIn("/var/run/girotron-bcm5762.log", bloco)

    def test_bcm5762_trace_falls_back_to_tmp_and_messages(self):
        # qwin-s59e: sem /var/run/girotron-bcm5762.log, o netinit tem de ir
        # buscar o rasto a /tmp (alternativa do driver) e, em ultimo caso,
        # as linhas do driver no /var/log/messages (o printf dele).
        source = NETINIT.read_text(encoding="utf-8", errors="replace")
        bloco = source.split("rasto_driver()")[1].split("rasto_pci")[0]
        self.assertIn("/tmp/girotron-bcm5762.log", bloco)
        self.assertIn("/var/log/messages", bloco)
        self.assertIn("grep 'bcm5762'", bloco)
        self.assertIn("tail -n 400 /var/log/messages", bloco)

    def test_netinit_prepares_the_trace_as_root(self):
        # qwin-s59f: o driver corre como SERVICE_LOGIN (uid 12) e o /var/run e'
        # 0755 do root -> open(O_CREAT) da' EACCES (errno=13).  O netinit cria
        # os ficheiros e da'-lhes 666 ANTES do `service up` do candidato.
        source = NETINIT.read_text(encoding="utf-8", errors="replace")
        self.assertIn("preparar_rasto()", source)
        self.assertIn("/bin/chmod 666", source)
        bloco = source.split("tentar_candidato()")[1].split("try_driver")[0]
        self.assertIn("preparar_rasto", bloco)


class S59ImageTests(unittest.TestCase):
    def test_proof_card_exists(self):
        # regra do projeto: depois das correccoes ha' um cartao de prova com o
        # ensaio (S59-bcm5762.png, gerado por tmp-s59/prova.py).
        png = TOOLS / "tmp-s59/S59-bcm5762.png"
        self.assertTrue(png.exists(), png)
        self.assertGreater(png.stat().st_size, 20000)
        prova = (TOOLS / "tmp-s59/prova.py").read_text(encoding="utf-8",
                                                        errors="replace")
        self.assertIn("S59-bcm5762.png", prova)
        self.assertIn("preparar_rasto", prova)

    def test_image_adds_the_driver_and_the_conf(self):
        text = IMG.read_text(encoding="utf-8", errors="replace")
        self.assertIn('"service/bcm5762"', text)
        self.assertIn('"etc/system.conf.d/bcm5762"', text)
        self.assertIn("etc/girotron-netinit", text)
        self.assertIn("/root/obj.i386-nonpae/minix/drivers/net/bcm5762/bcm5762",
                      text)


if __name__ == "__main__":
    unittest.main()
