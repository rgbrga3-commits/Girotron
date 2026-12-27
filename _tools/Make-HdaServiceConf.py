#!/usr/bin/env python3
"""Gera o ficheiro de servico do driver hdaudio (estilo /etc/system.conf.d/).

O MINIX procura a configuracao de um servico, por ordem, em
`/etc/system.conf.d/<nome-do-binario>` e so depois no `/etc/system.conf`
global (ver `minix/commands/service/parse.c`, `parse_config`). Como o nome
consultado vem do **path do binario**, um driver que precise de mais
permissoes do que as do `service` do binario onde foi colocado tem de ser
instalado com o seu proprio ficheiro (e o seu proprio nome) -- e o que fazem
o `usbd`, o `e1000`, o `usb_storage`, etc.

Este utilitario escreve esse ficheiro. O nome do servico tem de ser igual ao
nome do ficheiro (e ao nome do binario em /service).

Permissoes:
  PRIVCTL  -- sys_privctl (o servico pode ajustar privilegios)
  UMAP     -- sys_umap / vm_map_phys do BAR0
  IRQCTL   -- sys_irqsetpolicy da interrupcao
  DEVIO    -- espaco de configuracao PCI
  (vm)     -- NAO se declara "vm BASIC": o BASIC restringe as chamadas de VM e
              o alloc_contig() dos buffers DMA do audio passa a falhar
              ("failed to allocate dma buffer for a channel"). O es1370
              oficial tambem nao declara "vm" -- ver es1370 no system.conf.
  pci device VVVV:DDDD -- identidades HDA aceites (Intel, AMD FCH, ATI,
                          NVIDIA, SiS, VIA)

Uso:
    python3 Make-HdaServiceConf.py <nome-do-servico> <ficheiro-de-saida>
"""

import sys

TEMPLATE = """service {name}
{{
\tdescr\t\t"Intel High Definition Audio (HDA/Azalia)";
\tsystem
\t\tPRIVCTL\t\t#  4
\t\tUMAP\t\t# 14
\t\tIRQCTL\t\t# 19
\t\tDEVIO\t\t# 21
\t;
\tipc
\t\tSYSTEM pm rs tty ds vfs vm amddev devman log
\t\tpci
\t;
\tpci device\t8086:2668;
\tpci device\t8086:27d8;
\tpci device\t8086:269a;
\tpci device\t8086:284b;
\tpci device\t8086:293e;
\tpci device\t8086:3a3e;
\tpci device\t8086:3b56;
\tpci device\t8086:811b;
\tpci device\t8086:080a;
\tpci device\t8086:0f04;
\tpci device\t8086:160c;
\tpci device\t8086:9c20;
\tpci device\t8086:a170;
\tpci device\t1022:780d;
\tpci device\t1022:781d;
\tpci device\t1022:15e3;
\tpci device\t1002:4383;
\tpci device\t1002:439d;
\tpci device\t1002:1308;
\tpci device\t10de:026c;
\tpci device\t10de:0371;
\tpci device\t10de:055c;
\tpci device\t10de:0774;
\tpci device\t10de:0bea;
\tpci device\t10de:0d9c;
\tpci device\t10de:0e0b;
\tpci device\t1039:7502;
\tpci device\t1106:3288;
\tuid\t\t0;
}};
"""


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2

    name, target = argv[1], argv[2]
    with open(target, "w", encoding="utf-8") as handle:
        handle.write(TEMPLATE.format(name=name))

    print("escrito: {} (service {})".format(target, name))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))