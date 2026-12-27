#!/usr/bin/env python3
"""Le o BOOT.CFG real de uma imagem GiroTron e mostra as linhas do menu."""
import sys
from pathlib import Path

sys.path.insert(0, "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools")
import replace_girotron_ramroot as rr

img = Path(sys.argv[1])
with img.open("rb") as disk:
    volume = rr.read_volume(disk)
    rec = rr.locate_boot_config(disk, volume)
    disk.seek(rec["extent"] * rr.BLOCK_SIZE)
    data = disk.read(rec["size"])

print("BOOT.CFG: %d bytes (extent %d)" % (rec["size"], rec["extent"]))
n = 0
for line in data.splitlines():
    if not line.strip():
        continue
    n += 1
    print("%2d| %s" % (n, line.decode("latin-1")))
print("--- ocorrencias de legacy/controller ---")
txt = data.decode("latin-1")
print("legacy:", txt.count("legacy"))
print("girotron_usb_controller:", txt.count("girotron_usb_controller"))
