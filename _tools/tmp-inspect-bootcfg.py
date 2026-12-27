#!/usr/bin/env python3
"""Inspecciona o BOOT.CFG dentro da imagem (ISO9660) para o lote do monitor."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import replace_girotron_ramroot as rr

img = Path(sys.argv[1])
with img.open("rb") as disk:
    volume = rr.read_volume(disk)
    record = rr.locate_boot_config(disk, volume)
    print("registro:", {k: record[k] for k in record
                        if k not in ("directory_data",)})
    disk.seek(record["extent"] * rr.BLOCK_SIZE)
    data = disk.read(record["size"])
print("--- BOOT.CFG (%d bytes) ---" % len(data))
print(data.decode("latin-1"))
print("--- fim ---")
