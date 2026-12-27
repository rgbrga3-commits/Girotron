#!/usr/bin/env python3
"""S58 (2026-12-26): o e1000 e o virtio_net a panicar no HP sem placa.

Sonda do HP (26-12 10:25, imagem S57), /var/log/messages via netinit:

    Dec 26 10:24:01 minix kernel: e1000(196646): panic: sys_irqsetpolicy failed: -1
    Dec 26 10:24:49 minix kernel: virtio_net(196654): panic: virtio-net: No device found

O HP tem um Realtek 8168: nao ha placa Intel nem virtio.  O netinit sobe os
quatro candidatos e o e1000/virtio_net MORREM em panic:

  - e1000: `e1000_probe()` nao ve dispositivo (o ACL so' tem IDs Intel) mas o
    `e1000_init()` chamava o `e1000_init_hw()` na mesma -> `sys_irqsetpolicy
    (e->irq=0, ...)` -> EPERM (-1) -> panic.  Um driver de rede tem de
    responder `DL_CONF_REPLY` com ENXIO, como o rtl8169;
  - virtio_net: `panic("virtio-net: No device found")` no `sef_cb_init_fresh`.
    Passa a anunciar-se e a responder ENXIO ao DL_CONF (estado `net_dev ==
    NULL`); o laco principal e o `notify` ficam guardados.

Tambem se guarda o vendor do e1000 (`vid == 0x8086`): o ACL e' que filtra, mas
se um dia for por classe o e1000 nao pode agarrar uma placa de outro fabricante.

Idempotente (marca GT-S58).  Uso:
    python3 tmp-s58-netdrv-patch.py [raiz da arvore minix]
"""
import sys
from pathlib import Path

DEFAULT = "/root/minix-nonpae-fix-ps2/minix"
MARK = "GT-S58"


def sub1(text, old, new, what):
    n = text.count(old)
    if n != 1:
        raise SystemExit("patch netdrv %s: esperava 1 ocorrencia, achei %d"
                         % (what, n))
    return text.replace(old, new, 1)


def patch_e1000(text):
    # 1. sem placa detectada -> ENXIO (nunca o e1000_init_hw com irq=0)
    text = sub1(text,
        "    /* Initialize hardware, if needed. */\n"
        "    if (!(e->status & E1000_ENABLED) && !(e1000_init_hw(e)))\n",
        "    /*\n"
        "     * GT-S58 (2026-12-26): SEM PLACA NAO SE CHAMA O e1000_init_hw.\n"
        "     * No HP (Realtek 8168) o e1000_probe() nao ve dispositivo (o ACL\n"
        "     * so' tem IDs Intel) e ficava ENABLED=0 com e->irq=0; o\n"
        "     * e1000_init_hw() chamava sys_irqsetpolicy(0, ...), que devolve\n"
        "     * EPERM (-1), e o driver morria em panic:\n"
        "     *   e1000(196646): panic: sys_irqsetpolicy failed: -1\n"
        "     * Um driver de rede responde DL_CONF ENXIO sem placa, como o\n"
        "     * rtl8169 -- e o netinit passa ao candidato seguinte.\n"
        "     */\n"
        "    if (!(e->status & E1000_DETECTED)) {\n"
        "        printf(\"%s: sem placa Intel no PCI -> DL_CONF ENXIO\\n\",\n"
        "            e->name);\n"
        "        reply_mess.m_type  = DL_CONF_REPLY;\n"
        "        reply_mess.m_netdrv_net_dl_conf.stat = ENXIO;\n"
        "        mess_reply(mp, &reply_mess);\n"
        "        return;\n"
        "    }\n"
        "\n"
        "    /* Initialize hardware, if needed. */\n"
        "    if (!(e->status & E1000_ENABLED) && !(e1000_init_hw(e)))\n",
        "e1000 sem placa")

    # 2. guarda de vendor depois do skip loop
    text = sub1(text,
        "\tif (!(r = pci_next_dev(&devind, &vid, &did)))\n"
        "\t{\n"
        "\t    return FALSE;\n"
        "\t}\n"
        "    }\n"
        "    /*\n"
        "     * Successfully detected an Intel Pro/1000 on the PCI bus.\n"
        "     */\n",
        "\tif (!(r = pci_next_dev(&devind, &vid, &did)))\n"
        "\t{\n"
        "\t    return FALSE;\n"
        "\t}\n"
        "    }\n"
        "    /* GT-S58: o ACL e' o filtro normal; esta guarda evita que um ACL\n"
        "     * por classe faca o e1000 agarrar uma placa de outro fabricante. */\n"
        "    if (vid != 0x8086)\n"
        "        return FALSE;\n"
        "    /*\n"
        "     * Successfully detected an Intel Pro/1000 on the PCI bus.\n"
        "     */\n",
        "e1000 vendor")
    return text


def patch_virtio(text):
    # 1. sem dispositivo nao e' panic
    text = sub1(text,
        "\tif (virtio_net_probe((int)instance) != OK)\n"
        "\t\tpanic(\"%s: No device found\", name);\n",
        "\t/*\n"
        "\t * GT-S58 (2026-12-26): sem dispositivo NAO e' panic.  No HP (sem\n"
        "\t * virtio) o candidato era dado como falhado com\n"
        "\t *   virtio_net(196654): panic: virtio-net: No device found\n"
        "\t * (sonda de 26-12).  Um driver de rede anuncia-se e responde\n"
        "\t * ENXIO ao DL_CONF; `net_dev == NULL` e' o estado \"sem placa\".\n"
        "\t */\n"
        "\tif (virtio_net_probe((int)instance) != OK) {\n"
        "\t\tnet_dev = NULL;\n"
        "\t\tnetdriver_announce();\n"
        "\t\treturn(OK);\n"
        "\t}\n",
        "virtio init")

    # 2. DL_CONF -> ENXIO quando nao ha placa
    text = sub1(text,
        "static void\nvirtio_net_conf(message *m)\n"
        "{\n"
        "\t/* TODO: Add the multicast, broadcast filtering etc. */\n"
        "\tint i, r;\n"
        "\n"
        "\tmessage reply;\n"
        "\n",
        "static void\nvirtio_net_conf(message *m)\n"
        "{\n"
        "\t/* TODO: Add the multicast, broadcast filtering etc. */\n"
        "\tint i, r;\n"
        "\n"
        "\tmessage reply;\n"
        "\n"
        "\t/* GT-S58: sem placa -> ENXIO (o inet fica em limbo e o netinit\n"
        "\t * passa ao candidato seguinte). */\n"
        "\tif (net_dev == NULL) {\n"
        "\t\treply.m_type = DL_CONF_REPLY;\n"
        "\t\treply.m_netdrv_net_dl_conf.stat = ENXIO;\n"
        "\t\tif ((r = ipc_send(m->m_source, &reply)) != OK)\n"
        "\t\t\tpanic(\"%s: ipc_send to %d failed (%d)\", name,\n"
        "\t\t\t\tm->m_source, r);\n"
        "\t\treturn;\n"
        "\t}\n"
        "\n",
        "virtio conf")

    # 3. laco principal guardado
    text = sub1(text,
        "\twhile (TRUE) {\n"
        "\n"
        "\t\tvirtio_net_refill_rx_queue();\n",
        "\twhile (TRUE) {\n"
        "\n"
        "\t\tif (net_dev != NULL)\t/* GT-S58: sem placa nao ha filas */\n"
        "\t\t\tvirtio_net_refill_rx_queue();\n",
        "virtio laco")

    # 4. notify guardado
    text = sub1(text,
        "static void\nvirtio_net_notify(message *m)\n"
        "{\n",
        "static void\nvirtio_net_notify(message *m)\n"
        "{\n"
        "\tif (net_dev == NULL)\t/* GT-S58: sem placa */\n"
        "\t\treturn;\n"
        "\n",
        "virtio notify")
    return text


def main():
    base = Path(sys.argv[1] if len(sys.argv) > 1 else DEFAULT)
    for rel, fn in (("drivers/net/e1000/e1000.c", patch_e1000),
                    ("drivers/net/virtio_net/virtio_net.c", patch_virtio)):
        path = base / rel
        if not path.exists():
            raise SystemExit("nao encontrei %s" % path)
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        if MARK in text:
            print("ja' tem", MARK, "->", path)
            continue
        novo = fn(text)
        path.write_text(novo, encoding="utf-8", errors="surrogateescape")
        print("escrito", path, len(novo))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
