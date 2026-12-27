#!/usr/bin/env python3
"""Repara a corrupcao "rn" -> "n" deixada por um perl mal citado no shell.

Um `perl -i -pe "s/\r\n/\n/g"` invocado por uma camada que comeu as barras
invertidas transforma-se em `s/rn/n/g`, o que estraga todas as palavras com
"rn": `return` -> `retun`, `errno` -> `erno` (e, se passar duas vezes,
`eno`). Este utilitario desfaz isso de forma determinista e normaliza as
terminacoes de linha para LF.

Uso:
    python3 _tools/tests/fix_rn_corruption.py ficheiro [ficheiro ...]
"""

import re
import sys
from pathlib import Path


def repair(text):
    counts = {
        "retun": text.count("retun"),
        "erno": text.count("erno"),
        "eno": len(re.findall(r"(?<![A-Za-z_])eno(?![A-Za-z_])", text)),
        "stncmp": text.count("stncmp"),
    }
    text = text.replace("retun", "return")
    text = text.replace("erno", "errno")
    text = re.sub(r"(?<![A-Za-z_])eno(?![A-Za-z_])", "errno", text)
    # Funcoes da libc com "rn" que o mesmo acidente cortou.
    text = text.replace("stncmp", "strncmp")
    text = text.replace("stncpy", "strncpy")
    text = text.replace("stncat", "strncat")
    text = text.replace("stnlen", "strnlen")
    text = re.sub(r"(?<![A-Za-z_])stncasecmp(?![A-Za-z_])", "strncasecmp", text)
    # Identificadores deste projeto com "rn" ("learn" -> "lean").
    text = text.replace("girotron_ipc_lean", "girotron_ipc_learn")
    # Comandos de shell com "rn".
    text = text.replace("diname", "dirname")
    text = text.replace("\r\n", "\n")
    return text, counts


def main():
    if len(sys.argv) < 2:
        raise SystemExit("uso: fix_rn_corruption.py ficheiro [ficheiro ...]")
    failed = 0
    for argument in sys.argv[1:]:
        path = Path(argument)
        if not path.is_file():
            print("{}: nao existe".format(path), file=sys.stderr)
            failed += 1
            continue
        original = path.read_bytes()
        text, counts = repair(original.decode("utf-8", "surrogateescape"))
        repaired = text.encode("utf-8", "surrogateescape")
        if repaired != original:
            path.write_bytes(repaired)
        print("{}: retun={retun} erno={erno} eno={eno}{}".format(
            path, " (corrigido)" if repaired != original else " (sem alteracoes)",
            **counts))
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())