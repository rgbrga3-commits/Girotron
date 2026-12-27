#!/usr/bin/env python3
"""S58 (2026-12-26): o rtl8169 nao via a placa do HP pelo PCI.

Sonda do HP (26-12 10:25, imagem S57), rasto do driver:

    rtl8169: probe: pci_first_dev sem dispositivo
    rtl8169: DL_CONF -> ENXIO (re_seen=0)

ou seja o servidor PCI respondeu 0 dispositivos ao rtl8169.  O ACL do
`/etc/system.conf.d/rtl8169` filtra por `pci device` (10 IDs fixos, com
`10ec:8168` na lista): se o ID da placa do HP nao for exactamente um deles (ou
se o `visible()` do PCI nao o aceitar) o driver fica sem placa e o netinit
acaba em SEM-DRIVER, com o icone NET amarelo.

GT-S58:
  - o `system.conf.d/rtl8169` da' tambem `pci class 2/0;` (Ethernet, qualquer
    ID) -- ver tmp-s58-img.py / system.conf.d/rtl8169;
  - aqui, em rl_probe(), o driver passa a percorrer os dispositivos visiveis e a
    aceitar so' Realtek (10ec:*, menos o 8139 que tem o seu proprio driver) e
    as marcas que o ACL antigo listava; cada visivel fica no rasto
    (`probe: visivel devind=N vvvv:dddd`) para se ver o ID verdadeiro;
  - o rasto e' TRUNCADO no arranque de cada instancia (`unlink`) para o netinit
    poder ler `DL_CONF -> ENXIO` sem esperar os 20 s do hostaddr.

Idempotente (marca GT-S58).  Precisa do rtl8169.c com GT-S56 (S56).
Uso: python3 tmp-s58-rtl8169-patch.py [caminho do rtl8169.c]
"""
import sys
from pathlib import Path

DEFAULT = "/root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169/rtl8169.c"
MARK = "GT-S58"


def sub1(text, old, new, what):
    n = text.count(old)
    if n != 1:
        raise SystemExit("patch rtl8169 %s: esperava 1 ocorrencia, achei %d"
                         % (what, n))
    return text.replace(old, new, 1)


ACEITA = '''/*
 * GT-S58 (2026-12-26): a placa e' deste driver?
 *
 * O ACL do system.conf.d/rtl8169 passou a ser por CLASSE (`pci class 2/0;`,
 * Ethernet) porque no HP o `pci_first_dev` devolvia 0 com a lista de IDs
 * antiga.  Quem filtra passa a ser o driver: qualquer Realtek (10ec:*, menos
 * o 8139, que tem o /service/rtl8139) e as outras marcas que estavam no ACL.
 */
static int rl_aceita(u16_t vid, u16_t did)
{
\tif (vid == 0x10ec)
\t\treturn did != 0x8139;
\tif (vid == 0x1186 && did == 0x4300) return 1;
\tif (vid == 0x1259 && did == 0xc107) return 1;
\tif (vid == 0x1385 && did == 0x8169) return 1;
\tif (vid == 0x16ec && did == 0x0116) return 1;
\tif (vid == 0x1737 && did == 0x1032) return 1;
\treturn 0;
}

'''


def main():
    src = Path(sys.argv[1] if len(sys.argv) > 1 else DEFAULT)
    if not src.exists():
        raise SystemExit("nao encontrei %s" % src)
    text = src.read_text(encoding="utf-8", errors="surrogateescape")
    if MARK in text:
        print("ja' tem", MARK, "->", src)
        return 0
    if "GT-S56" not in text:
        raise SystemExit("o rtl8169.c nao tem o rasto GT-S56 (ver S56)")

    # 1. rasto truncado no arranque de cada instancia
    text = sub1(text,
        '\trl_trace("init: comecei (instance=%d)", re_instance);\t/* GT-S56 */\n',
        '\t/* GT-S58: rasto novo por cada arranque do driver -- o netinit le\n'
        '\t * este ficheiro para saber que o driver respondeu ENXIO (sem\n'
        '\t * placa) sem esperar os 20 s do tecto do hostaddr. */\n'
        '\t(void) unlink(RL_TRACE_PATH);\n'
        '\trl_trace("init: comecei (instance=%d)", re_instance);\t/* GT-S56 */\n',
        "unlink do rasto")

    # 2. rl_aceita() antes de rl_probe()
    text = sub1(text,
        "/*===========================================================================*\n"
        " *\t\t\t\trl_probe\t\t\t\t     *\n"
        " *===========================================================================*/\n"
        "static int rl_probe(rep, skip)\n",
        ACEITA +
        "/*===========================================================================*\n"
        " *\t\t\t\trl_probe\t\t\t\t     *\n"
        " *===========================================================================*/\n"
        "static int rl_probe(rep, skip)\n",
        "rl_aceita")

    # 3. rl_probe: percorrer os visiveis e filtrar no driver
    text = sub1(text,
        '\tr = pci_first_dev(&devind, &vid, &did);\n'
        '\tif (r == 0) {\n'
        '\t\trl_trace("probe: pci_first_dev sem dispositivo");\t/* GT-S56 */\n'
        '\t\treturn 0;\n'
        '\t}\n'
        '\trl_trace("probe: devind=%d %04x:%04x", devind,\t/* GT-S56 */\n'
        '\t\t(unsigned) vid, (unsigned) did);\n'
        '\n'
        '\twhile (skip--) {\n'
        '\t\tr = pci_next_dev(&devind, &vid, &did);\n'
        '\t\tif (!r) {\n'
        '\t\t\trl_trace("probe: sem dispositivo depois do skip");\n'
        '\t\t\treturn 0;\n'
        '\t\t}\n'
        '\t}\n',
        '\tr = pci_first_dev(&devind, &vid, &did);\n'
        '\tif (r == 0) {\n'
        '\t\trl_trace("probe: pci_first_dev sem dispositivo");\t/* GT-S56 */\n'
        '\t\treturn 0;\n'
        '\t}\n'
        '\t/* GT-S58 (2026-12-26): o PCI responde agora por CLASSE (2/0 =\n'
        '\t * Ethernet, /etc/system.conf.d/rtl8169) e nao so\' pelos 10 IDs\n'
        '\t * da lista: no HP o `pci_first_dev` devolvia 0 e a placa nao\n'
        '\t * chegava ao driver.  Quem filtra passa a ser daqui: so\' Realtek\n'
        '\t * (10ec:*, menos o 8139) e as marcas do ACL antigo.  Cada visivel\n'
        '\t * fica no rasto -- e\' assim que se ve o ID verdadeiro da placa. */\n'
        '\twhile (r) {\n'
        '\t\trl_trace("probe: visivel devind=%d %04x:%04x", devind,\n'
        '\t\t\t(unsigned) vid, (unsigned) did);\t/* GT-S58 */\n'
        '\t\tif (rl_aceita(vid, did)) {\n'
        '\t\t\tif (skip <= 0)\n'
        '\t\t\t\tbreak;\n'
        '\t\t\tskip--;\n'
        '\t\t}\n'
        '\t\tr = pci_next_dev(&devind, &vid, &did);\n'
        '\t}\n'
        '\tif (!r) {\n'
        '\t\trl_trace("probe: sem placa Realtek suportada (ver visiveis)");\n'
        '\t\treturn 0;\n'
        '\t}\n'
        '\trl_trace("probe: devind=%d %04x:%04x", devind,\t/* GT-S56 */\n'
        '\t\t(unsigned) vid, (unsigned) did);\n',
        "rl_probe")

    src.write_text(text, encoding="utf-8", errors="surrogateescape")
    print("escrito", src, len(text))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
