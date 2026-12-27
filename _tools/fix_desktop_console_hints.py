"""Alinha os textos do console com a sonda-binario (2026-12-18).

O console ainda dizia que a `sonda` abre /dev (versao antiga). Agora ela e' o
binario /usr/bin/sonda, que so' le os registos de /var/run.
"""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\minix"
            r"\commands\girotron\girotron_desktop.c")

text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")

pairs = [
    (
        '"Console: `sonda` + ENTER varre o arranque; TAB escolhe botao; "',
        '"Console: `sonda` + ENTER le os registos de /var/run; TAB escolhe "',
    ),
    (
        '"ALT+TAB janelas; COPIAR -> /var/run", rgb(37, 99, 235), 1,',
        '"botao; ALT+TAB janelas; COPIAR -> /var/run", rgb(37, 99, 235), 1,',
    ),
    (
        '"sonda  (no de /dev, servicos e registos; vai para o clipboard)"',
        '"sonda  (so\' leitura dos registos de /var/run; vai para o clipboard)"',
    ),
]
for old, new in pairs:
    assert old in text, "nao encontrado: %r" % old
    text = text.replace(old, new)

if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("textos do console actualizados")