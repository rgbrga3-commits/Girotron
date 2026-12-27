#!/usr/bin/env python3
"""S44P: instrumenta o e1000 com rasto para a consola de debug do QEMU.

Porque: o `DL_CONF` do `inet` fica pendurado e o serial deixa de responder
quando o sistema pendura -- o rasto por `/dev/tty00`/ficheiros nao serve.
Os drivers de rede tem `system DEVIO` e NAO tem linhas `io` no system.conf
(logo o kernel nao lhes poe CHECK_IO_PORT) e podem escrever na porta 0xE9.
Com `-device isa-debugcon,iobase=0xe9,chardev=...` no QEMU tudo o que for
escrito nessa porta cai directamente num ficheiro do host: nao depende do
VFS, do tty, do RS nem do arranque do resto do sistema.

Uso:
    python3 tmp-e1000-dbgcon.py            # patcheia /root/minix-src/... (guarda copia)
    python3 tmp-e1000-dbgcon.py --restore  # devolve o e1000.c original

O e1000.c fica com uma copia limpa em `e1000.c.s44p-clean`; o script e'
idempotente (marca E44P_DBGCON).
"""
import re
import shutil
import sys
from pathlib import Path

SRC = Path("/root/minix-src/minix/drivers/net/e1000/e1000.c")
CLEAN = SRC.with_name("e1000.c.s44p-clean")
MARK = "E44P_DBGCON"

HELPER = r'''
/* S44P: rasto na porta 0xE9 (isa-debugcon do QEMU). Ver tmp-e1000-dbgcon.py. */
#include <minix/syslib.h>
static void e1k_tr(const char *s)
{
    while (*s)
        (void) sys_outb(0xe9, (u32_t)(unsigned char)*s++);
}
static void e1k_trn(const char *s, int v)
{
    char b[128], d[12];
    int i = 0;
    unsigned int u;

    while (*s && i < 100)
        b[i++] = *s++;
    if (v < 0) {
        b[i++] = '-';
        u = (unsigned int)(-v);
    } else
        u = (unsigned int)v;
    { int j = 0;
      if (u == 0) d[j++] = '0';
      while (u > 0) { d[j++] = (char)('0' + (u % 10)); u /= 10; }
      while (j > 0 && i < 120) b[i++] = d[--j];
    }
    b[i++] = '\n';
    b[i] = '\0';
    e1k_tr(b);
}
/* E44P_DBGCON */
'''

# (regex, substituicao) -- cada padrao tem de aparecer exactamente uma vez
PATCHES = [
    # 1) helpers depois dos includes
    (r'(#include "e1000_pci\.h"\n)', None),
    # 2) laco principal: tipo e origem de cada mensagem
    (r'\n([ \t]*switch \(m\.m_type\))',
     '\n\te1k_trn("E1K msg type=", m.m_type);\n'
     '\te1k_trn("E1K msg from=", m.m_source);\n\\1'),
    # 3) e1000_init
    (r'(E1000_DEBUG\(3, \("e1000: init\(\)\\n"\)\);\n)',
     '\\1\n    e1k_tr("E1K init()\\n");\n'),
    (r'([ \t]*first_time = 0;\n[ \t]*e1000_init_pci\(\);[ \t]*\n)',
     '\\1    e1k_tr("E1K init: pci+probe done\\n");\n'),
    (r'(\n[ \t]*reply_mess\.m_type  = DL_CONF_REPLY;\n[ \t]*reply_mess\.m_netdrv_net_dl_conf\.stat = ENXIO;)',
     '\n    e1k_tr("E1K init_hw FALHOU (ENXIO)\\n");\\1'),
    (r'(memcpy\(reply_mess\.m_netdrv_net_dl_conf\.hw_addr, e->address\.ea_addr,\n[ \t]*sizeof\(reply_mess\.m_netdrv_net_dl_conf\.hw_addr\)\);\n[ \t]*mess_reply\(mp, &reply_mess\);\n)',
     '\\1    e1k_tr("E1K DL_CONF_REPLY ok\\n");\n'),
    # 4) e1000_init_pci: a volta ao servico pci
    (r'([ \t]*/\* Initialize the PCI bus\. \*/\n[ \t]*pci_init\(\);\n)',
     '    e1k_tr("E1K pci_init begin\\n");\n\\1    e1k_tr("E1K pci_init fim\\n");\n'),
    # 5) e1000_probe
    (r'([ \t]*if \(\(r = pci_first_dev\(&devind, &vid, &did\)\) == 0\)\n[ \t]*\{\n[ \t]*return FALSE;\n[ \t]*\}\n)',
     '\\1    e1k_trn("E1K pci_first_dev r=", r);\n'),
    (r'(\n[ \t]*if \(\(r = pci_reserve_ok\(devind\)\) != OK\))',
     '\n    e1k_tr("E1K pci_reserve begin\\n");\\1'),
    (r'(\n[ \t]*e->regs  = vm_map_phys\(SELF, \(void \*\) base, size\);\n)',
     '\n    e1k_tr("E1K vm_map_phys begin\\n");\\1    e1k_tr("E1K vm_map_phys fim\\n");\n'),
    # 6) e1000_init_hw
    (r'(static int e1000_init_hw\(e\)\ne1000_t \*e;\n\{\n)',
     '\\1    e1k_tr("E1K init_hw begin\\n");\n'),
    (r'(panic\("sys_irqenable failed: %d", r\);\n[ \t]*\}\n)',
     '\\1    e1k_tr("E1K irq ok\\n");\n'),
    (r'(/\* Reset hardware\. \*/\n[ \t]*e1000_reset_hw\(e\);\n)',
     '\\1    e1k_tr("E1K reset done\\n");\n'),
    (r'(\n[ \t]*e1000_init_addr\(e\);\n[ \t]*e1000_init_buf\(e\);\n)',
     '\\1    e1k_tr("E1K addr+buf done\\n");\n'),
]


def main():
    restore = "--restore" in sys.argv[1:]
    text = SRC.read_text()
    if restore:
        if not CLEAN.exists():
            print("sem copia limpa:", CLEAN)
            return 1
        SRC.write_text(CLEAN.read_text())
        CLEAN.unlink()
        print("e1000.c restaurado")
        return 0
    if MARK in text:
        print("e1000.c ja' instrumentado")
        return 0
    if not CLEAN.exists():
        shutil.copyfile(SRC, CLEAN)
    falhas = []
    for pattern, repl in PATCHES:
        if repl is None:
            new, n = re.subn(pattern, lambda m: m.group(1) + HELPER, text,
                             count=1)
        else:
            new, n = re.subn(pattern, lambda m: repl.replace("\\1", m.group(1)),
                             text, count=1)
        if n != 1:
            falhas.append(pattern)
            continue
        text = new
    if falhas:
        for pattern in falhas:
            print("padrao nao encontrado (ou repetido):", pattern)
        return 1
    SRC.write_text(text)
    print("e1000.c instrumentado (%d marcas)" % (len(PATCHES) - 1))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
