#!/usr/bin/env python3
"""Regenera minix-3.3.0-usbd-root-ports.patch com 'diff -u' do sistema."""
import os
import subprocess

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
    with open(OUT + ".orig-diff", "wb") as f:
        f.write(old)

chunks = []
for rel in FILES:
    base_path = os.path.join(BASE, rel)
    src_path = os.path.join(SRC, rel)
    if not (os.path.isfile(base_path) and os.path.isfile(src_path)):
        print("skip (missing):", rel)
        continue
    proc = subprocess.run(
        ["diff", "-u", "--label", "a/" + rel, "--label", "b/" + rel,
         base_path, src_path],
        capture_output=True, text=True)
    if proc.stdout:
        chunks.append(proc.stdout)

with open(OUT, "w", encoding="utf-8", newline="") as f:
    for chunk in chunks:
        f.write(chunk)

print("wrote", OUT, "bytes", os.path.getsize(OUT))