"""Lista os nomes de registos do diretorio raiz cd9660 de uma imagem."""
import struct
import sys

path = sys.argv[1]
with open(path, "rb") as handle:
    handle.seek(16 * 2048)
    pvd = handle.read(2048)
    print("PVD type={} id={}".format(pvd[0], pvd[1:6]))
    root = pvd[156:190]
    lba = struct.unpack_from("<I", root, 2)[0]
    size = struct.unpack_from("<I", root, 10)[0]
    print("root lba={} size={}".format(lba, size))
    handle.seek(lba * 2048)
    data = handle.read(size)

index = 0
while index < len(data):
    length = data[index]
    if length == 0:
        index = ((index // 2048) + 1) * 2048
        continue
    record = data[index:index + length]
    name = record[33:33 + record[32]]
    print("  {!r} extent={} size={}".format(
        name, struct.unpack_from("<I", record, 2)[0],
        struct.unpack_from("<I", record, 10)[0]))
    index += length