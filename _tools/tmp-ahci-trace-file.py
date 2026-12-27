#!/usr/bin/env python3
"""Converte as marcas de diagnostico do `ahci` para `ahci_trace()` (ficheiro).

O `printf` do servico vai para um ficheiro bufferizado e perde o fim quando o
driver morre; `ahci_trace()` escreve linha a linha num ficheiro proprio. Este
script troca as chamadas antigas por chamadas novas e diz quantas trocou.
"""

import re
import sys

PATH = ("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/"
    "storage/ahci/ahci.c")

# marca normalizada -> (expressao do valor, tem valor?)
MARKS = {
    "portareg": ("(unsigned long) ps->reg", True),
    "portaallocok": ("(unsigned long) (ps - port_state)", True),
    "portaresetok": ("(unsigned long) (ps - port_state)", True),
    "init1bar": ("0", False),
    "init2base": ("(unsigned long) base", True),
    "init3mapear": ("(unsigned long) hba_state.nr_ports", True),
    "init4mapeado": ("(unsigned long) hba_state.base", True),
    "init5reset": ("0", False),
    "init6resetfeito": ("0", False),
    "init7mappingfeito": ("0", False),
    "init8cap": ("(unsigned long) cap", True),
    "init9porta": ("(unsigned long) port", True),
    "init10irq": ("(unsigned long) hba_state.irq", True),
}

CALL = re.compile(r'printf\(\s*"ahci: ([^"]*)"[^;]*?\);', re.S)


def main():
    with open(PATH, "r", encoding="latin-1") as handle:
        text = handle.read()

    counts = {}

    def replace(match):
        tag = re.sub(r"[^a-z0-9]", "", match.group(1).lower().replace("%08x", "")
            .replace("%u", "").replace("%d", "").replace("%s", ""))
        if tag.startswith("ahci"):
            tag = tag[4:]
        entry = MARKS.get(tag)
        if entry is None:
            return match.group(0)
        value, has_value = entry
        counts[tag] = counts.get(tag, 0) + 1
        return 'ahci_trace("%s", %s, %d);' % (match.group(1).strip(),
            value, 1 if has_value else 0)

    text = CALL.sub(replace, text)
    with open(PATH, "w", encoding="latin-1") as handle:
        handle.write(text)
    for tag in sorted(counts):
        print("%-20s %d" % (tag, counts[tag]))
    print("total: %d" % sum(counts.values()))
    return 0


if __name__ == "__main__":
    sys.exit(main())