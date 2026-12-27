#!/usr/bin/env python3
"""Gera o patch formal do guard 'forced legacy controller opt-in'.

Corre no WSL. Le o usbd_i386.c ja corrigido, reconstroi o original removendo o
guard e escreve um diff unificado em minix/patches/ (formato a/ b/ compativel
com 'patch -p1'), para ficar no inventario de patches do projeto.
"""
import difflib

TARGET = "/root/minix-src/minix/drivers/usb/usbd/base/i386/usbd_i386.c"
OUT = ("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/"
       "minix/patches/minix-3.3.0-usb-forced-legacy-optin.patch")
REL = "minix/drivers/usb/usbd/base/i386/usbd_i386.c"

GUARD_START = "\t\t\t/*\n\t\t\t * GiroTron: tomar um controlador legado"
GUARD_END = "\t\t\t\tcontinue;\n\t\t\t}\n\t\t\t/*\n\t\t\t * require_devices=0:"

with open(TARGET, "r", encoding="utf-8") as handle:
    new_text = handle.read()

start = new_text.find(GUARD_START)
end = new_text.find(GUARD_END)
if start < 0 or end < 0:
    raise SystemExit("nao encontrei o guard para gerar o patch")
# O guard vai de GUARD_START ate ao inicio do bloco 'require_devices=0'.
end += len("\t\t\t\tcontinue;\n\t\t\t}\n")
old_text = new_text[:start] + new_text[end:]

diff = difflib.unified_diff(
    old_text.splitlines(keepends=True),
    new_text.splitlines(keepends=True),
    fromfile="a/" + REL,
    tofile="b/" + REL,
    n=3,
)
with open(OUT, "w", encoding="utf-8") as handle:
    handle.writelines(diff)
print("patch escrito em", OUT)
