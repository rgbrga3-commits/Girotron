#!/usr/bin/env python3
"""Acrescenta a entrada `service hdaudio` ao system.conf da RAM-root.

O Reincarnation Server so concede a um servico as chamadas de sistema e os
dispositivos PCI que estiverem declarados no system.conf. Sem esta entrada o
driver arranca, apanha `SYS_IRQCTL`/`SYS_DEVIO` negados e morre (o RS responde
`specified endpoint is not alive`).

As permissoes copiam a dos outros drivers de audio/PCI:
  UMAP    -- vm_map_phys() do BAR0 e alloc_contig() dos aneis/buffers
  IRQCTL  -- sys_irqsetpolicy()/sys_irqenable() da interrupcao
  DEVIO   -- acesso ao espaco de configuracao PCI (libpci)
  pci device VVVV:DDDD -- identidades HDA aceites

Uso:
    python3 Add-HdaSystemConf.py <system.conf> <saida>
"""

import sys

ENTRY = """service {name}
{{
\tsystem
\t\tPRIVCTL\t\t\t#  4
\t\tUMAP\t\t\t# 14
\t\tIRQCTL\t\t\t# 19
\t\tDEVIO\t\t\t# 21
\t;
\tvm
\t\tBASIC\t\t\t# mmap()/alloc_contig() e vm_map_phys()
\t;
\tipc
\t\tSYSTEM pm rs tty ds vm vfs
\t\tpci inet lwip amddev
\t;
\tpci device\t8086:2668;
\tpci device\t8086:27d8;
\tpci device\t8086:284b;
\tpci device\t8086:293e;
\tpci device\t8086:3a3e;
\tpci device\t8086:3b56;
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
\tuid 0;
}};

"""


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2

    source, target = argv[1], argv[2]
    name = argv[3] if len(argv) > 3 else "hdaudio"
    entry = ENTRY.format(name=name)

    with open(source, "r", encoding="utf-8", errors="surrogateescape") as handle:
        text = handle.read()

    if "service " + name + "\n" in text:
        print("entrada ja presente; nada a fazer")
        with open(target, "w", encoding="utf-8", errors="surrogateescape") as out:
            out.write(text)
        return 0

    marker = "service hello\n"
    if marker in text:
        text = text.replace(marker, entry + marker, 1)
    else:
        text = text + "\n" + entry

    with open(target, "w", encoding="utf-8", errors="surrogateescape") as handle:
        handle.write(text)

    print("escrito:", target, "(service " + name + ")")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))