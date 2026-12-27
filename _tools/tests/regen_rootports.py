#!/usr/bin/env python3
"""Regenera minix-3.3.0-usbd-root-ports.patch como diff pristina->atual."""
import os
import difflib

PROJECT = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix"
SRC = "/root/minix-src"
BASE = "/root/minix-pristine"
OUT = os.path.join(PROJECT, "minix/patches/minix-3.3.0-usbd-root-ports.patch")

FILES = [
    "minix/drivers/usb/usbd/include/usbd/hcd_interface.h",
    "minix/drivers/usb/usbd/hcd/hcd.c",
    "minix/drivers/usb/usbd/include/usbd/hcd_common.h",
    "minix/drivers/usb/usbd/hcd/hcd_common.c",
    "minix/drivers/usb/usbd/hcd/musb/musb_am335x.c",
]

if os.path.exists(OUT):
    with open(OUT, "rb") as f:
        old = f.read()
    with open(OUT + ".orig-20261127", "wb") as f:
        f.write(old)

chunks = []
for rel in FILES:
    base_path = os.path.join(BASE, rel)
    src_path = os.path.join(SRC, rel)
    if not (os.path.isfile(base_path) and os.path.isfile(src_path)):
        print("skip (missing):", rel)
        continue
    with open(base_path, "r", encoding="utf-8", errors="replace") as f:
        base_lines = f.readlines()
    with open(src_path, "r", encoding="utf-8", errors="replace") as f:
        src_lines = f.readlines()
    chunks.extend(difflib.unified_diff(
        base_lines, src_lines,
        fromfile="a/" + rel, tofile="b/" + rel, lineterm="\n"))

with open(OUT, "w", encoding="utf-8", newline="\n") as f:
    for line in chunks:
        f.write(line if line.endswith("\n") else line + "\n")

print("wrote", OUT, len(chunks), "linhas")