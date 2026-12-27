#!/usr/bin/env python3
"""Encontra scripts com shebang + CRLF (o MINIX nao os consegue executar).

Um script guardado no Windows (`#!/bin/sh\\r\\n`) faz o kernel procurar o
interpretador `/bin/sh\\r`, que nao existe: o `sh` responde
"sh: /caminho/script: not found" e o script nunca corre. Foi o que aconteceu em
2026-12-11 com `etc/devmand/scripts/block` na RAM-root: sem esse script o
devmand nao criava os nos `/dev/usb_diskNpM` do pendrive e o Eolita ficava so
com a RAM-disk (`USB-ERROS-E-RESOLUCOES.md` §38).

Uso:
    python3 Check-GiroTron-CrlfScripts.py [diretorio ...]
"""

import pathlib
import sys

PROJECT = pathlib.Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix")
DEFAULT_ROOTS = [
    PROJECT / "minix" / "releasetools",
    PROJECT / "_tools",
]
SUFFIXES = {".sh", ".rc", ".local", ".py", ".cfg", ".conf", ""}


def first_line_has_cr(path):
    try:
        head = path.open("rb").read(4096)
    except OSError:
        return False
    if not head.startswith(b"#!"):
        return False
    line = head.split(b"\n", 1)[0]
    return line.endswith(b"\r")


def main(argv):
    roots = [pathlib.Path(item) for item in argv[1:]] or DEFAULT_ROOTS
    bad = 0
    seen = 0
    for root in roots:
        if root.is_file():
            files = [root]
        else:
            files = sorted(path for path in root.rglob("*") if path.is_file())
        for path in files:
            if path.suffix not in SUFFIXES:
                continue
            seen += 1
            if first_line_has_cr(path):
                print("CRLF no shebang: {}".format(path))
                bad += 1
    print("{} ficheiros vistos; {} com shebang CRLF".format(seen, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
