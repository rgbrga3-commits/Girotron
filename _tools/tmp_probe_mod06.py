"""Sonda ao modulo MOD06_MEMORY: ELF, segmentos e procura do cabecalho da RAM-root."""
import struct
import sys

EXTENT = 53670
SIZE = 85056328

with open(sys.argv[1], "rb") as handle:
    handle.seek(EXTENT)
    data = handle.read(SIZE)

print("modulo: {} bytes  magic={!r}".format(len(data), data[:4]))
if data[:4] == b"\x7fELF":
    phoff = struct.unpack_from("<I", data, 28)[0]
    phentsize, phnum = struct.unpack_from("<HH", data, 42)
    print("phoff={} phentsize={} phnum={}".format(phoff, phentsize, phnum))
    for index in range(phnum):
        base = phoff + index * phentsize
        fields = struct.unpack_from("<IIIIIIII", data, base)
        print("  ph{} type={} off={} vaddr={} filesz={} memsz={}".format(
            index, fields[0], fields[1], fields[2], fields[4], fields[5]))

for pattern, label in ((b"\x00\x00\x00\x14", "LE 335544320"),
                       (b"\x14\x00\x00\x00", "BE 335544320")):
    start = data.find(pattern)
    hits = 0
    while start >= 0 and hits < 5:
        print("{} em +{}: {}".format(
            label, start, " ".join("{:02x}".format(byte)
                                   for byte in data[start:start + 12])))
        start = data.find(pattern, start + 1)
        hits += 1
    print("{}: {} ocorrencias".format(label, hits))

print("primeiros 32 bytes: {}".format(data[:32].hex()))
print("ultimos 32 bytes  : {}".format(data[-32:].hex()))