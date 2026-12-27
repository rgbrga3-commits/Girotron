#!/usr/bin/env python3
"""GT-S59 (2026-12-26): monta o driver bcm5762 na arvore do MINIX.

Sonda do HP (26-12 14:32, imagem S58):

    dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00
    rtl8169: probe: visivel devind=27 14e4:1687
    rtl8169: probe: sem placa Realtek suportada (ver visiveis)

14e4:1687 e' a Broadcom BCM5762 (NetXtreme, sub 103c:2215 = HP).  Nao ha
driver Broadcom no MINIX -> driver novo, com o nucleo tg3 do iPXE
(tg3.h/tg3_hw.c/tg3_phy.c) e a ligacao libnetdriver do rtl8169.

Este script:
  1. monta tg3.h = cabecalho do tg3.h do iPXE (ate' aos structs dos
     descritores) + a cauda propria (tg3_tail_{a,b,c}.h);
  2. adapta tg3_hw.c e tg3_phy.c (includes, pci_* -> bcm_*, 5762);
  3. junta bcm5762_{a..g}.c num so' bcm5762.c e copia bcm5762.h,
     Makefile e bcm5762.conf;
  4. poe `bcm5762' no drivers/net/Makefile (SUBDIR).

Idempotente.  Uso (WSL): python3 tmp-s59-adapt.py
"""
import re
import sys
from pathlib import Path

BASE = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools")
REF = BASE / "tmp-s59-ref" / "ipxe"
SRC = BASE / "tmp-s59" / "src" / "bcm5762"
TREE = Path("/root/minix-nonpae-fix-ps2/minix/drivers/net/bcm5762")
NETMK = Path("/root/minix-nonpae-fix-ps2/minix/drivers/net/Makefile")
MARK = "GT-S59"


def resub1(text, pattern, repl, what):
    new, n = re.subn(pattern, repl, text, count=0, flags=re.M)
    if n != 1:
        raise SystemExit("adapt %s: esperava 1 ocorrencia, achei %d" % (what, n))
    return new


def build_tg3_h():
    lines = (REF / "tg3.h").read_text(encoding="utf-8").splitlines(True)
    cut = None
    for i, l in enumerate(lines):
        if "number of io_buffers to allocate" in l:
            cut = i
            break
    if cut is None:
        raise SystemExit("tg3.h: nao achei o fim dos structs")
    text = "".join(lines[:cut])

    text = resub1(text, r"^#undef ERRFILE\n#define ERRFILE ERRFILE_tg3\n",
                  "/* %s: sem o ERRFILE do iPXE */\n" % MARK, "ERRFILE")
    text = resub1(text,
        r"^struct ring_info \{\n\tstruct io_buffer\t\t\t\*iob;\n///\tdma_addr_t mapping;\n\};",
        "struct ring_info {\n\tu32\t\t\t\tbi;\t/* %s: indice do buffer */\n};"
        % MARK, "ring_info")
    text = resub1(text,
        r"^#define  TG3PCI_DEVICE_TIGON3_57762\t 0x1682$",
        "#define  TG3PCI_DEVICE_TIGON3_57762\t 0x1682\n"
        "#define  TG3PCI_DEVICE_TIGON3_5762\t 0x1687\t/* %s: BCM5762 (HP) */"
        % MARK, "id 5762")
    text = resub1(text,
        r"^#define   ASIC_REV_5761\t\t\t 0x5761$",
        "#define   ASIC_REV_5761\t\t\t 0x5761\n"
        "#define   ASIC_REV_5762\t\t\t 0x5762\t/* %s */" % MARK, "asic 5762")
    if not text.endswith("\n"):
        text += "\n"
    tail = ""
    for n in ("tg3_tail_a.h", "tg3_tail_b.h", "tg3_tail_c.h"):
        tail += (SRC / n).read_text(encoding="utf-8")
    return text + tail


def adapt_c(text, name):
    out = []
    done_inc = False
    for l in text.splitlines(True):
        if l.startswith("FILE_LICENCE"):
            out.append("/* %s: licenca original no cabecalho (GPL2) */\n" % MARK)
            continue
        if l.startswith("#include <"):
            continue
        if l.strip() == '#include "tg3.h"':
            out.append('#include "bcm5762.h"\n#include "tg3.h"\n'
                       '#include "bcm5762_softc.h"\n#include "mii_shim.h"\n')
            done_inc = True
            continue
        out.append(l)
    if not done_inc:
        raise SystemExit("%s: nao achei o include do tg3.h" % name)
    t = "".join(out)

    for a, b in (("pci_read_config_dword(", "bcm_r32("),
                 ("pci_write_config_dword(", "bcm_w32("),
                 ("pci_read_config_word(", "bcm_r16("),
                 ("pci_write_config_word(", "bcm_w16("),
                 ("pci_read_config_byte(", "bcm_r8("),
                 ("pci_write_config_byte(", "bcm_w8("),
                 ("pci_find_capability(", "bcm_find_cap("),
                 ("PCI_FUNC(tp->pdev->busdevfn)", "tp->pdev->func")):
        t = t.replace(a, b)

    if name == "tg3_hw.c":
        t = t.replace("tp->dev->ll_addr", "tp->dev->hw_addr")
        t = resub1(t, r"struct net_device \*dev = tp->dev;",
                   "struct bcm_softc *dev = tp->dev;", "get_device_address")
        t = resub1(t,
            r"static void __tg3_set_rx_mode\(struct net_device \*dev\)\n"
            r"\{\tDBGP\(\"%s\\n\", __func__\);\n\n"
            r"\tstruct tg3 \*tp = dev->priv;",
            "/* %s: sem net_device -- aceitar tudo (o tg3 faz o resto) */\n"
            "static void __tg3_set_rx_mode(struct tg3 *dev)\n"
            "{\n\tstruct tg3 *tp = dev;" % MARK, "set_rx_mode")
        t = resub1(t, r"__tg3_set_rx_mode\(tp->dev\);",
                   "__tg3_set_rx_mode(tp);", "chamada set_rx_mode")
        t = resub1(t,
            r"\t\t    tp->pdev->device == TG3PCI_DEVICE_TIGON3_5720\)\n"
            r"\t\t\tbcm_r32\(tp->pdev,\n"
            r"\t\t\t\t\t      TG3PCI_GEN2_PRODID_ASICREV,",
            "\t\t    tp->pdev->device == TG3PCI_DEVICE_TIGON3_5720 ||\n"
            "\t\t    tp->pdev->device == TG3PCI_DEVICE_TIGON3_5762)\t/* %s */\n"
            "\t\t\tbcm_r32(tp->pdev,\n"
            "\t\t\t\t\t      TG3PCI_GEN2_PRODID_ASICREV," % MARK, "GEN2 5762")
        t = resub1(t,
            r"\tif \(GET_ASIC_REV\(tp->pci_chip_rev_id\) == ASIC_REV_57765 \|\|\n"
            r"\t    GET_ASIC_REV\(tp->pci_chip_rev_id\) == ASIC_REV_57766 \|\|\n"
            r"\t    tg3_flag\(tp, 5717_PLUS\)\)\n"
            r"\t\ttg3_flag_set\(tp, 57765_PLUS\);",
            "\tif (GET_ASIC_REV(tp->pci_chip_rev_id) == ASIC_REV_57765 ||\n"
            "\t    GET_ASIC_REV(tp->pci_chip_rev_id) == ASIC_REV_57766 ||\n"
            "\t    GET_ASIC_REV(tp->pci_chip_rev_id) == ASIC_REV_5762 ||\t/* %s */\n"
            "\t    tg3_flag(tp, 5717_PLUS))\n"
            "\t\ttg3_flag_set(tp, 57765_PLUS);" % MARK, "57765_PLUS 5762")
    return t


def main():
    TREE.mkdir(parents=True, exist_ok=True)

    (TREE / "tg3.h").write_text(build_tg3_h(), encoding="utf-8")

    for n in ("tg3_hw.c", "tg3_phy.c"):
        src = (REF / n).read_text(encoding="utf-8")
        (TREE / n).write_text(adapt_c(src, n), encoding="utf-8")

    parts = []
    for c in ("bcm5762_a.c", "bcm5762_b.c", "bcm5762_c.c", "bcm5762_d.c",
              "bcm5762_e.c", "bcm5762_f.c", "bcm5762_g.c"):
        parts.append((SRC / c).read_text(encoding="utf-8"))
    (TREE / "bcm5762.c").write_text("".join(parts), encoding="utf-8")

    for n in ("bcm5762.h", "bcm5762_softc.h", "mii_shim.h", "Makefile",
              "bcm5762.conf"):
        (TREE / n).write_text((SRC / n).read_text(encoding="utf-8"),
                              encoding="utf-8")

    mk = NETMK.read_text(encoding="utf-8")
    if "bcm5762" not in mk:
        mk = mk.replace("SUBDIR+=\tatl2\n", "SUBDIR+=\tatl2\nSUBDIR+=\tbcm5762\n")
        NETMK.write_text(mk, encoding="utf-8")

    print("bcm5762 montado em", TREE)
    return 0


if __name__ == "__main__":
    sys.exit(main())
