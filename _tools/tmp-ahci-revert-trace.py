#!/usr/bin/env python3
"""Repoe `printf` nas marcas de diagnostico do driver ahci.

O libc minimo do driver (`-nodefaultlibs ... -lminc`) nao tem `fprintf` nem
`setvbuf`, pelo que as marcas tem de usar `printf`. Este script desfaz a
conversao que ficou a meio da ronda de 2026-12-12.
"""

import sys

PATH = ("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/"
    "storage/ahci/ahci.c")


def main():
    with open(PATH, "r", encoding="latin-1") as handle:
        text = handle.read()
    count = text.count("fprintf(stderr, ")
    text = text.replace("fprintf(stderr, ", "printf(")
    with open(PATH, "w", encoding="latin-1") as handle:
        handle.write(text)
    print("linhas repostas: %d" % count)
    return 0


if __name__ == "__main__":
    sys.exit(main())