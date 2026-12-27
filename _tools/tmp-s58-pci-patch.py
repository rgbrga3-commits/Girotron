#!/usr/bin/env python3
"""S58 (2026-12-26): o PCI nao mostrava a placa de rede ao rtl8169 no HP.

Sonda do HP (26-12 10:24/10:25, imagem S57), duas metades que juntas dizem tudo:

  1. `girotron-net.log` + rasto do driver:
       rtl8169: probe: pci_first_dev sem dispositivo
       rtl8169: DL_CONF -> ENXIO (re_seen=0)
     ...e o `e1000` PANICAVA no init (`sys_irqsetpolicy failed: -1`: sem placa
     detectada, `e->irq`=0, e o `e1000_init_hw` era chamado a mesma) e o
     `virtio_net` em `panic: No device found`.

  2. `girotron-pci-init.log` (ultimos 2048 B): o servidor PCI varreu 4 buses
     (`probe_bus_entered=0,1,2,3`), registou 28 dispositivos
     (`record_irq_begin=27`, o ultimo em `bus=3` com IRQ 19 pela ACPI) e
     terminou bem (`pci_intel_init=0`, `init_complete=0`) -- mas o rasto NAO
     tinha um unico `vid:did` nem o ACL com que respondeu ao driver, porque
     era dominado por `probe_bus_slot` (4 buses x 256 linhas) e o `debug` do
     PCI esta' a 0.

Este patch faz tres coisas no servidor PCI (arvore /root/minix-nonpae-fix-ps2,
objdir /root/obj.i386-nonpae -- a linhagem do /service/pci da imagem):

  A. RASTO.  `pci_trace()` (livre, variadico) para o mesmo
     /var/run/girotron-pci-init.log:
       dev <ind> <bus>.<dev>.<func> <vid>:<did> sub <subvid>:<subdid> cls b/s/i
       bridge_bus0 dev=<ind>           (ponte com Secondary Bus Number a 0)
       bridge_probe ind=.. busnr=.. dev=..
       complete_bridge ind=.. busnr=.. dev=..   (ponte numerada por nos)
       acl entry=.. label=.. endpoint=.. nrdev=.. nrcls=..   (RS -> PCI)
       first_dev caller=.. acl=.. nrdev=.. nrcls=.. / result=.. devind=..
       reserve caller=.. devind=.. result=..
     e SAI o rasto por slot (`probe_bus_slot`), que enchia o ficheiro e tapava
     a parte util na janela de 2048 B que a sonda mostra.

  B. PONTE COM BUS POR NUMERAR.  Em `complete_bridges()` o MINIX numerava o bus
     (PPB_SECBN/PPB_SUBORDBN) e nunca o varria: um dispositivo atras de uma
     ponte cujo firmware deixou o Secondary Bus Number a 0 (o `do_pcibridge`
     faz `continue` em `sbusn == 0`) ficava fora da tabela `pcidev[]` e um
     `pci_first_dev` respondia 0 -- "sem placa" sem mais explicacao.  Agora,
     depois de numerar: habilita-se a ponte (I/O + memoria + mestre) e chama-se
     `probe_bus(i)` + `do_pcibridge(i)` (o `complete_bars()` que vem a seguir
     trata dos BAR dos dispositivos novos).

  C. ACL NAO E' MAIS O FILTRO DA PLACA REAL.  O `system.conf.d/rtl8169` passa a
     ter `pci class 2/0;` (Ethernet, qualquer ID) -- quem filtra passa a ser o
     driver (GT-S58 no rtl8169.c: so' aceita 10ec:* e as marcas do ACL antigo).
     Mesmo que o ID do 8168 do HP nao seja exactamente `10ec:8168`, o PCI
     mostra-o ao driver; e o rasto acima diz qual e'.

Idempotente (marca GT-S58).  Uso:
    python3 tmp-s58-pci-patch.py [raiz da arvore minix]
"""
import sys
from pathlib import Path

DEFAULT = "/root/minix-nonpae-fix-ps2/minix"
MARK = "GT-S58"


def sub1(text, old, new, what):
    n = text.count(old)
    if n < 1:
        raise SystemExit("patch pci: nao encontrei o trecho '%s'" % what)
    return text.replace(old, new, 1)


TRACE_FUNC = '''/*
 * GT-S58 (2026-12-26): RASTO LIVRE no mesmo /var/run/girotron-pci-init.log.
 *
 * A sonda do HP de 26-12 mostrou o rtl8169 a dizer `probe: pci_first_dev sem
 * dispositivo` (e o e1000 a panicar sem placa), mas o rasto do PCI (ultimos
 * 2048 B) so' tinha etapas e os slots varridos: sem UM `vid:did` e sem o ACL
 * com que o servidor respondeu ao driver.  Aqui grava-se o que faltava:
 * dispositivo (`dev ...`), ACL do RS (`acl ...`) e cada first_dev/reserve.
 */
void pci_trace(const char *fmt, ...)
{
\tchar buf[200];
\tva_list ap;
\tFILE *fp;
\tint n;

\tva_start(ap, fmt);
\tn = vsnprintf(buf, sizeof(buf), fmt, ap);
\tva_end(ap);
\tif (n < 0)
\t\treturn;
\tbuf[sizeof(buf) - 1] = '\\0';

\tfp = fopen("/var/run/girotron-pci-init.log", "a");
\tif (fp == NULL)
\t\treturn;
\t(void) fprintf(fp, "%s\\n", buf);
\t(void) fclose(fp);
}
'''


def patch_pci_c(text):
    # (a) includes: <stdarg.h> para o pci_trace
    text = sub1(text,
        "#include <stdlib.h>\n#include <stdio.h>\n#include <minix/sysutil.h>\n",
        "#include <stdlib.h>\n#include <stdio.h>\n"
        "#include <stdarg.h>\t/* GT-S58: vsnprintf do pci_trace */\n"
        "#include <minix/sysutil.h>\n",
        "includes")

    # (b) pci_trace a seguir a pci_init_trace
    anchor = ("\tif (write_result < 0)\n"
              "\t\tprintf(\"PCI: cannot write init trace\\n\");\n}\n")
    text = sub1(text, anchor, anchor + "\n" + TRACE_FUNC, "pci_trace")

    # (c) sai o rasto por slot (4 buses x 256 linhas)
    text = sub1(text,
        "\t\t\tpcidev[devind].pd_busnr= busnr;\n"
        "\t\t\tpcidev[devind].pd_dev= dev;\n"
        "\t\t\tpcidev[devind].pd_func= func;\n"
        "\t\t\tpci_init_trace(\"probe_bus_slot\",\n"
        "\t\t\t\t(int)((dev << 3) | func));\n",
        "\t\t\tpcidev[devind].pd_busnr= busnr;\n"
        "\t\t\tpcidev[devind].pd_dev= dev;\n"
        "\t\t\tpcidev[devind].pd_func= func;\n"
        "\t\t\t/* GT-S58: sai o rasto por slot (4 buses x 256 linhas);\n"
        "\t\t\t * o que interessa e' o dispositivo encontrado (abaixo). */\n",
        "probe_bus_slot")

    # (d) rasto do dispositivo encontrado (bus:dev.func, vid:did, classe)
    text = sub1(text,
        "\t\t\tpcidev[devind].pd_inuse= 0;\n"
        "\t\t\tpcidev[devind].pd_bar_nr= 0;\n",
        "\t\t\tpcidev[devind].pd_inuse= 0;\n"
        "\t\t\tpcidev[devind].pd_bar_nr= 0;\n"
        "\t\t\t/* GT-S58: o dispositivo tal como o PCI o viu. */\n"
        "\t\t\tpci_trace(\"dev %d %u.%u.%u %04x:%04x sub %04x:%04x \"\n"
        "\t\t\t\t\"cls %02x/%02x/%02x\", devind, (unsigned) busnr,\n"
        "\t\t\t\t(unsigned) dev, (unsigned) func, (unsigned) vid,\n"
        "\t\t\t\t(unsigned) did, (unsigned) sub_vid,\n"
        "\t\t\t\t(unsigned) sub_did, (unsigned) baseclass,\n"
        "\t\t\t\t(unsigned) subclass, (unsigned) infclass);\n",
        "dev trace")

    # (e) do_pcibridge: ponte com bus 0 e antes de cada probe_bus
    text = sub1(text,
        "\t\tif (sbusn == 0)\n"
        "\t\t{\n"
        "\t\t\tprintf(\"Secondary bus number not initialized\\n\");\n"
        "\t\t\tcontinue;\n"
        "\t\t}\n"
        "\t\tpcibus[ind].pb_needinit= 0;\n"
        "\n"
        "\t\tprobe_bus(ind);\n",
        "\t\tif (sbusn == 0)\n"
        "\t\t{\n"
        "\t\t\tprintf(\"Secondary bus number not initialized\\n\");\n"
        "\t\t\tpci_trace(\"bridge_bus0 dev=%d\", devind);\t/* GT-S58 */\n"
        "\t\t\tcontinue;\n"
        "\t\t}\n"
        "\t\tpcibus[ind].pb_needinit= 0;\n"
        "\n"
        "\t\tpci_trace(\"bridge_probe ind=%d busnr=%d dev=%d\",\t/* GT-S58 */\n"
        "\t\t\tind, (int) sbusn, devind);\n"
        "\t\tprobe_bus(ind);\n",
        "do_pcibridge")

    # (f) complete_bridges: habilitar a ponte e varrer o bus numerado por nos
    text = sub1(text,
        "\t\tpci_attr_w8(devind, PPB_PRIMBN, prim_busnr);\n"
        "\t\tpci_attr_w8(devind, PPB_SECBN, freebus);\n"
        "\t\tpci_attr_w8(devind, PPB_SUBORDBN, freebus);\n",
        "\t\tpci_attr_w8(devind, PPB_PRIMBN, prim_busnr);\n"
        "\t\tpci_attr_w8(devind, PPB_SECBN, freebus);\n"
        "\t\tpci_attr_w8(devind, PPB_SUBORDBN, freebus);\n"
        "\n"
        "\t\t/* GT-S58 (2026-12-26): ATE' AQUI o bus era numerado e NUNCA\n"
        "\t\t * varrido.  O do_pcibridge() faz `continue` quando o\n"
        "\t\t * Secondary Bus Number vem a 0 (ponte que o firmware nao\n"
        "\t\t * programou), e um dispositivo atras dela (a NIC do HP?) nunca\n"
        "\t\t * entrava na tabela pcidev[]: o `pci_first_dev` do driver\n"
        "\t\t * respondia 0 e o netinit ficava em SEM-DRIVER.  Agora\n"
        "\t\t * habilita-se a ponte (I/O + memoria + mestre) e varre-se. */\n"
        "\t\tpci_attr_w16(devind, PCI_CR, pci_attr_r16(devind, PCI_CR) |\n"
        "\t\t\tPCI_CR_IO_EN | PCI_CR_MEM_EN | PCI_CR_MAST_EN);\n"
        "\t\tpci_trace(\"complete_bridge ind=%d busnr=%d dev=%d\",\n"
        "\t\t\ti, freebus, devind);\n"
        "\t\tprobe_bus(i);\n"
        "\t\tdo_pcibridge(i);\n",
        "complete_bridges")
    return text


def patch_main_c(text):
    # do_first_dev: ACL + resultado
    text = sub1(text,
        "\taclp= find_acl(mp->m_source);\n"
        "\n"
        "\tif (!aclp && debug)\n"
        "\t\tprintf(\"PCI: do_first_dev: no acl for caller %d\\n\",\n"
        "\t\t\tmp->m_source);\n"
        "\n"
        "\tr= pci_first_dev_a(aclp, &devind, &vid, &did);\n",
        "\taclp= find_acl(mp->m_source);\n"
        "\n"
        "\t/* GT-S58: o ACL com que o PCI responde ao driver fica no rasto. */\n"
        "\tpci_trace(\"first_dev caller=%d acl=%d nrdev=%d nrcls=%d\",\n"
        "\t\tmp->m_source, aclp != NULL ? 1 : 0,\n"
        "\t\taclp != NULL ? aclp->rsp_nr_device : -1,\n"
        "\t\taclp != NULL ? aclp->rsp_nr_class : -1);\n"
        "\n"
        "\tif (!aclp && debug)\n"
        "\t\tprintf(\"PCI: do_first_dev: no acl for caller %d\\n\",\n"
        "\t\t\tmp->m_source);\n"
        "\n"
        "\tr= pci_first_dev_a(aclp, &devind, &vid, &did);\n"
        "\tpci_trace(\"first_dev result=%d devind=%d\", r,\t/* GT-S58 */\n"
        "\t\tr == 1 ? devind : -1);\n",
        "do_first_dev")

    # do_next_dev: resultado
    text = sub1(text,
        "\tr= pci_next_dev_a(aclp, &devind, &vid, &did);\n"
        "\tif (r == 1)\n",
        "\tr= pci_next_dev_a(aclp, &devind, &vid, &did);\n"
        "\tpci_trace(\"next_dev caller=%d result=%d\", mp->m_source, r);\n"
        "\tif (r == 1)\n",
        "do_next_dev")

    # do_set_acl: o ACL registado (sempre, nao so' com debug)
    text = sub1(text,
        "\tpci_acl[i].inuse= 1;\n"
        "\tif(debug)\n",
        "\tpci_acl[i].inuse= 1;\n"
        "\t/* GT-S58: o ACL que o RS registou (sempre, nao so' com debug). */\n"
        "\tpci_trace(\"acl entry=%d label=%s endpoint=%d nrdev=%d nrcls=%d\",\n"
        "\t\ti, pci_acl[i].acl.rsp_label, pci_acl[i].acl.rsp_endpoint,\n"
        "\t\tpci_acl[i].acl.rsp_nr_device, pci_acl[i].acl.rsp_nr_class);\n"
        "\tif(debug)\n",
        "do_set_acl")

    # do_reserve: resultado
    text = sub1(text,
        "\tmp->m_type= pci_reserve_a(devind, mp->m_source, aclp);\n",
        "\tmp->m_type= pci_reserve_a(devind, mp->m_source, aclp);\n"
        "\tpci_trace(\"reserve caller=%d devind=%d result=%d\",\t/* GT-S58 */\n"
        "\t\tmp->m_source, devind, mp->m_type);\n",
        "do_reserve")
    return text


def patch_pci_h(text):
    return sub1(text,
        "int sef_cb_init_fresh(int type, sef_init_info_t *info);\n",
        "int sef_cb_init_fresh(int type, sef_init_info_t *info);\n"
        "void pci_trace(const char *fmt, ...);\t/* GT-S58: rasto livre */\n",
        "pci.h")


def main():
    base = Path(sys.argv[1] if len(sys.argv) > 1 else DEFAULT)
    pci_c = base / "drivers/bus/pci/pci.c"
    main_c = base / "drivers/bus/pci/main.c"
    pci_h = base / "drivers/bus/pci/pci.h"
    for path in (pci_c, main_c, pci_h):
        if not path.exists():
            raise SystemExit("nao encontrei %s" % path)
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        if MARK in text:
            print("ja' tem", MARK, "->", path)
            continue
        if path == pci_c:
            novo = patch_pci_c(text)
        elif path == main_c:
            novo = patch_main_c(text)
        else:
            novo = patch_pci_h(text)
        path.write_text(novo, encoding="utf-8", errors="surrogateescape")
        print("escrito", path, len(novo))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
