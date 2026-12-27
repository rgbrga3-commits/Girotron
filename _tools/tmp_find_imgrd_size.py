"""Procura no MOD06_MEMORY os valores ligados ao tamanho do blob imgrd."""
import struct
import sys

EXTENT = 53670
SIZE = 85056328

with open(sys.argv[1], "rb") as handle:
    handle.seek(EXTENT * 2048)
    data = handle.read(SIZE)

for value, label in ((84976611, "imgrd_size"), (84976607, "comprimido"),
                     (84976988, "filesz seg1"), (85038276, "memsz seg1"),
                     (335544320, "descomprimido")):
    pattern = struct.pack("<I", value)
    start = data.find(pattern)
    hits = 0
    while start >= 0 and hits < 4:
        print("{}={} em +{}: {}".format(
            label, value, start,
            data[max(0, start - 12):start + 12].hex()))
        start = data.find(pattern, start + 1)
        hits += 1
    if not hits:
        print("{}={}: nao encontrado".format(label, value))