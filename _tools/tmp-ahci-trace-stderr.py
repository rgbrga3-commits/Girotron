#!/usr/bin/env python3
"""Manda as marcas de diagnostico do driver ahci para stderr (sem buffer).

O stdout do servico vai para um ficheiro e, com buffer, as ultimas linhas
perdem-se quando o driver morre (SIGSEGV). O stderr nao tem buffer, pelo que a
ordem do registo fica fiavel. So' toca nas linhas `ahci: init N` / `ahci: porta
N` que esta ronda acrescentou.
"""

import re
import sys

PATH = ("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/"
    "storage/ahci/ahci.c")


def main():
    with open(PATH, "r", encoding="latin-1") as handle:
        text = handle.read()
    pattern = re.compile(r'(?<![A-Za-z_])printf\((\s*"ahci: (?:init|porta) )')

    def replace(match):
        return 'fprintf(stderr, ' + match.group(1).strip()

    new_text, count = pattern.subn(replace, text)
    with open(PATH, "w", encoding="latin-1") as handle:
        handle.write(new_text)
    print("linhas convertidas: %d" % count)
    return 0


if __name__ == "__main__":
    sys.exit(main())