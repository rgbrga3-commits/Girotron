#!/usr/bin/env python3
"""S56 (2026-12-25): rasto do driver rtl8169 num FICHEIRO (GT-S56).

Porque: a sonda do HP (25-12 16:49, imagem S54F) mostrou o netinit a falhar os
4 candidatos no DL_CONF (`rtl8169=nao(dl=0)`) e a seccao
`mensagens dos drivers (via /var/log/messages):` VAZIA -- nem uma linha do
driver.  A causa: no HP o `/usr/etc/rc` nunca chega ao `up log -dev /dev/klog`
nem ao `daemonize syslogd` (o rc.local fica preso no `wait` do worker do
boot-log USB, e a lista de processos da sonda mostra isso: nao ha `log`, nem
`syslogd`, nem `random`/`pty`/`uds`/`ipc`), logo nao ha `/var/log/messages` e
os printf() do driver nao chegam a lado nenhum.  Sem eles nao se distingue
"nao achou a placa" de "achou a placa e prendeu-se" nem de "nao recebeu o
DL_CONF".

Agora cada marco do driver vai tambem para /var/run/girotron-rtl8169.log (RAM,
visivel na sonda), em write() curto sem buffers.  O driver precisa de `ipc vfs`
no /etc/system.conf.d/rtl8169 da imagem (feito em tmp-s56-img.py).

Idempotente (marca GT-S56).  Uso:
    python3 tmp-s56-rtl8169-patch.py [caminho do rtl8169.c]
"""
import sys
from pathlib import Path

DEFAULT = "/root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169/rtl8169.c"
MARK = "GT-S56"

TRACE_HELPER = '''
/*
 * GT-S56 (2026-12-25): RASTO EM FICHEIRO (ver _tools/S44-DIAGNOSTICO-REDE.md
 * sec. 22).  No HP nao ha /var/log/messages (o /usr/etc/rc sobe `log` e o
 * syslogd depois do rc.local, e o rc.local ficava preso no worker do
 * boot-log USB), logo os printf() do driver nao sao visiveis.  Cada marco vai
 * para /var/run/girotron-rtl8169.log (RAM), em write() curto e sem buffers:
 * a sonda le /var/run.  Falha em silencio se o ficheiro nao abrir (o driver
 * continua a funcionar como antes).
 */
#define RL_TRACE_PATH "/var/run/girotron-rtl8169.log"

static void rl_trace(const char *fmt, ...)
{
\tchar buf[192];
\tint n, m, fd;
\tva_list ap;

\tn = snprintf(buf, sizeof(buf), "rtl8169: ");
\tif (n < 0 || n >= (int) sizeof(buf))
\t\treturn;
\tva_start(ap, fmt);
\tm = vsnprintf(buf + n, sizeof(buf) - (size_t) n, fmt, ap);
\tva_end(ap);
\tif (m < 0)
\t\treturn;
\tn += m;
\tif (n > (int) sizeof(buf) - 2)
\t\tn = (int) sizeof(buf) - 2;
\tbuf[n++] = '\\n';
\tfd = open(RL_TRACE_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);
\tif (fd < 0) {
\t\tstatic int avisou = 0;

\t\tif (!avisou) {
\t\t\tavisou = 1;
\t\t\tprintf("rtl8169: rasto: open %s falhou (errno=%d uid=%d)\\n",
\t\t\t\tRL_TRACE_PATH, errno, (int) getuid());
\t\t}
\t\treturn;
\t}
\t(void) write(fd, buf, (size_t) n);
\tclose(fd);
}
'''


def sub1(text, old, new, what):
    n = text.count(old)
    if n != 1:
        raise SystemExit("patch %s: esperava 1 ocorrencia, achei %d" % (what, n))
    return text.replace(old, new)


def main():
    src = Path(sys.argv[1] if len(sys.argv) > 1 else DEFAULT)
    if not src.exists():
        raise SystemExit("nao encontrei %s" % src)
    text = src.read_text(encoding="utf-8", errors="surrogateescape")
    if MARK in text:
        print("ja' tem", MARK, "->", src)
        return 0

    # 1. includes + helper do rasto (depois do RL_ENVVAR)
    text = sub1(text,
        '#include <minix/vm.h>\t/* GT-S48: vm_map_phys (BAR em MMIO) */\n',
        '#include <minix/vm.h>\t/* GT-S48: vm_map_phys (BAR em MMIO) */\n'
        '#include <fcntl.h>\t/* GT-S56: rasto do driver em /var/run */\n'
        '#include <stdarg.h>\t/* GT-S56: vsnprintf */\n'
        '#include <errno.h>\t/* GT-S56: errno do open do rasto */\n',
        "includes")
    text = sub1(text,
        '#define RL_ENVVAR\t"RTLETH"\t/* Configuration */\n',
        '#define RL_ENVVAR\t"RTLETH"\t/* Configuration */\n' + TRACE_HELPER,
        "helper")

    # 2. init_fresh: onde ficou o arranque do servico
    text = sub1(text,
        '\t/* Claim buffer memory now. */\n'
        '\trl_init_buf(&re_state);\n'
        '\n'
        '\t/* Announce we are up! */\n'
        '\tnetdriver_announce();\n',
        '\trl_trace("init: comecei (instance=%d)", re_instance);\t/* GT-S56 */\n'
        '\t/* Claim buffer memory now. */\n'
        '\trl_init_buf(&re_state);\n'
        '\trl_trace("init: buffers prontos; a anunciar");\t/* GT-S56 */\n'
        '\n'
        '\t/* Announce we are up! */\n'
        '\tnetdriver_announce();\n'
        '\trl_trace("init: anunciado (drv.net.<label>)");\t/* GT-S56 */\n',
        "init_fresh")

    # 3. rl_init: DL_CONF recebido / ENXIO / OK
    text = sub1(text,
        '\tprintf("rtl8169: DL_CONF recebido\\n");\t/* GT-S48 */\n',
        '\tprintf("rtl8169: DL_CONF recebido\\n");\t/* GT-S48 */\n'
        '\trl_trace("DL_CONF recebido (first_time=%d)", first_time);\t/* GT-S56 */\n',
        "dl_conf")
    text = sub1(text,
        '\t\t\tprintf("%s: sem placa (re_seen=%d) -> DL_CONF ENXIO\\n",\n'
        '\t\t\t\trep->re_name, rep->re_seen);\t/* GT-S48 */\n',
        '\t\t\tprintf("%s: sem placa (re_seen=%d) -> DL_CONF ENXIO\\n",\n'
        '\t\t\t\trep->re_name, rep->re_seen);\t/* GT-S48 */\n'
        '\t\t\trl_trace("DL_CONF -> ENXIO (re_seen=%d)",\t/* GT-S56 */\n'
        '\t\t\t\trep->re_seen);\n',
        "dl_conf_enxio")
    text = sub1(text,
        '\treply_mess.m_type = DL_CONF_REPLY;\n'
        '\treply_mess.m_netdrv_net_dl_conf.stat = OK;\n',
        '\trl_trace("DL_CONF -> OK (mode=%d)", rep->re_mode);\t/* GT-S56 */\n'
        '\treply_mess.m_type = DL_CONF_REPLY;\n'
        '\treply_mess.m_netdrv_net_dl_conf.stat = OK;\n',
        "dl_conf_ok")

    # 4. rl_probe: o que o PCI devolveu e que caminho (I/O ou MMIO) seguiu
    text = sub1(text,
        '\tr = pci_first_dev(&devind, &vid, &did);\n'
        '\tif (r == 0)\n'
        '\t\treturn 0;\n'
        '\n'
        '\twhile (skip--) {\n'
        '\t\tr = pci_next_dev(&devind, &vid, &did);\n'
        '\t\tif (!r)\n'
        '\t\t\treturn 0;\n'
        '\t}\n',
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
        "probe_first_dev")
    text = sub1(text,
        '\tif (bar == 0) {\n'
        '\t\tprintf("%s: sem BAR utilizavel\\n", rep->re_name);\n'
        '\t\treturn 0;\n'
        '\t}\n',
        '\tif (bar == 0) {\n'
        '\t\tprintf("%s: sem BAR utilizavel\\n", rep->re_name);\n'
        '\t\trl_trace("probe: sem BAR utilizavel (bar0 e bar1 a 0)");\n'
        '\t\treturn 0;\n'
        '\t}\n',
        "probe_no_bar")
    text = sub1(text,
        '\t\tprintf("%s: registos em I/O 0x%lx\\n", rep->re_name,\n'
        '\t\t\t(unsigned long) rep->re_base_port);\n',
        '\t\tprintf("%s: registos em I/O 0x%lx\\n", rep->re_name,\n'
        '\t\t\t(unsigned long) rep->re_base_port);\n'
        '\t\trl_trace("probe: registos em I/O 0x%lx",\t/* GT-S56 */\n'
        '\t\t\t(unsigned long) rep->re_base_port);\n',
        "probe_io")
    text = sub1(text,
        '\t\t\tprintf("%s: vm_map_phys(0x%08lx) falhou\\n",\n'
        '\t\t\t\trep->re_name, (unsigned long) membase);\n',
        '\t\t\tprintf("%s: vm_map_phys(0x%08lx) falhou\\n",\n'
        '\t\t\t\trep->re_name, (unsigned long) membase);\n'
        '\t\t\trl_trace("probe: vm_map_phys(0x%08lx) falhou",\t/* GT-S56 */\n'
        '\t\t\t\t(unsigned long) membase);\n',
        "probe_mmio_fail")
    text = sub1(text,
        '\t\tprintf("%s: registos em MMIO 0x%08lx\\n", rep->re_name,\n'
        '\t\t\t(unsigned long) membase);\n',
        '\t\tprintf("%s: registos em MMIO 0x%08lx\\n", rep->re_name,\n'
        '\t\t\t(unsigned long) membase);\n'
        '\t\trl_trace("probe: registos em MMIO 0x%08lx",\t/* GT-S56 */\n'
        '\t\t\t(unsigned long) membase);\n',
        "probe_mmio")

    # 4b. BARs lidos (antes de decidir I/O ou MMIO)
    text = sub1(text,
        '\tbar = pci_attr_r32(devind, PCI_BAR);\n'
        '\tprintf("%s: %s %04x/%04x em %s bar0=0x%08lx bar1=0x%08lx irq=%d\\n",\n',
        '\tbar = pci_attr_r32(devind, PCI_BAR);\n'
        '\trl_trace("probe: bar0=0x%08lx bar1=0x%08lx irq=%d",\t/* GT-S56 */\n'
        '\t\t(unsigned long) bar,\n'
        '\t\t(unsigned long) pci_attr_r32(devind, PCI_BAR + 4),\n'
        '\t\t(int) pci_attr_r8(devind, PCI_ILR));\n'
        '\tprintf("%s: %s %04x/%04x em %s bar0=0x%08lx bar1=0x%08lx irq=%d\\n",\n',
        "probe_bars")

    # 5. rl_reset_hw: o reset e o modelo
    text = sub1(text,
        '\tif (rl_inb(port, RL_CR) & RL_CR_RST)\n'
        '\t\tprintf("rtl8169: reset failed to complete (CR=0x%x)\\n",\n'
        '\t\t\trl_inb(port, RL_CR));\t/* GT-S48: faltava o \\n */\n',
        '\tif (rl_inb(port, RL_CR) & RL_CR_RST)\n'
        '\t\tprintf("rtl8169: reset failed to complete (CR=0x%x)\\n",\n'
        '\t\t\trl_inb(port, RL_CR));\t/* GT-S48: faltava o \\n */\n'
        '\trl_trace("reset: CR=0x%02x (RST=%d)", rl_inb(port, RL_CR),\t/* GT-S56 */\n'
        '\t\t(rl_inb(port, RL_CR) & RL_CR_RST) ? 1 : 0);\n',
        "reset_cr")
    text = sub1(text,
        '\tprintf("%s: TCR=0x%08lx modelo=%s\\n", rep->re_name,\n'
        '\t\t(unsigned long) t, rep->re_model);\t/* GT-S48 */\n',
        '\tprintf("%s: TCR=0x%08lx modelo=%s\\n", rep->re_name,\n'
        '\t\t(unsigned long) t, rep->re_model);\t/* GT-S48 */\n'
        '\trl_trace("reset: TCR=0x%08lx modelo=%s", (unsigned long) t,\t/* GT-S56 */\n'
        '\t\trep->re_model);\n',
        "reset_tcr")

    # 6. rl_init_hw: MAC (prova de que o init_hw correu)
    text = sub1(text,
        '\t\tprintf("%s: MAC ", rep->re_name);\n'
        '\t\tfor (j = 0; j < 6; j++)\n'
        '\t\t\tprintf("%02x%c",\n'
        '\t\t\t\t(unsigned) rep->re_address.ea_addr[j],\n'
        '\t\t\t\tj < 5 ? \':\' : \'\\n\');\n',
        '\t\tprintf("%s: MAC ", rep->re_name);\n'
        '\t\tfor (j = 0; j < 6; j++)\n'
        '\t\t\tprintf("%02x%c",\n'
        '\t\t\t\t(unsigned) rep->re_address.ea_addr[j],\n'
        '\t\t\t\tj < 5 ? \':\' : \'\\n\');\n'
        '\t\trl_trace("init_hw ok: mac=%02x:%02x:%02x:%02x:%02x:%02x",\t/* GT-S56 */\n'
        '\t\t\t(unsigned) rep->re_address.ea_addr[0],\n'
        '\t\t\t(unsigned) rep->re_address.ea_addr[1],\n'
        '\t\t\t(unsigned) rep->re_address.ea_addr[2],\n'
        '\t\t\t(unsigned) rep->re_address.ea_addr[3],\n'
        '\t\t\t(unsigned) rep->re_address.ea_addr[4],\n'
        '\t\t\t(unsigned) rep->re_address.ea_addr[5]);\n',
        "init_hw_mac")

    return text


if __name__ == "__main__":
    data = main()
    if isinstance(data, str):
        src = Path(sys.argv[1] if len(sys.argv) > 1 else DEFAULT)
        src.write_text(data, encoding="utf-8", errors="surrogateescape")
        print("escrito", src, len(data))
