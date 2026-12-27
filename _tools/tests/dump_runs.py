#!/usr/bin/env python3
"""Despeja o runlist do $DATA de um registo (depuracao da fase 6)."""
import struct
import sys

path = sys.argv[1]
rec = int(sys.argv[2]) if len(sys.argv) > 2 else 17

with open(path, "rb") as stream:
    boot = stream.read(512)
    bytes_per_sector = struct.unpack_from("<H", boot, 0x0B)[0]
    sectors_per_cluster = boot[0x0D]
    cluster = bytes_per_sector * sectors_per_cluster
    mft_lcn = struct.unpack_from("<Q", boot, 0x30)[0]
    count = boot[0x40]
    if count > 127:
        count -= 256
    if count > 0:
        rsize = count * cluster
    elif count < 0:
        rsize = 1 << -count
    else:
        rsize = 1024
    stream.seek(mft_lcn * cluster + rec * rsize)
    raw = bytearray(stream.read(rsize))

print("cluster", cluster, "registo", rsize, "mft_lcn", mft_lcn)
if raw[:4] != b"FILE":
    print("nao e FILE:", bytes(raw[:4]))
    sys.exit(1)
usa_off = struct.unpack_from("<H", raw, 4)[0]
usa_cnt = struct.unpack_from("<H", raw, 6)[0]
sequence = struct.unpack_from("<H", raw, usa_off)[0]
print("seq", sequence, "usa_off", usa_off, "usa_cnt", usa_cnt)
for index in range(usa_cnt - 1):
    tail = (index + 1) * 512 - 2
    struct.pack_into("<H", raw, tail,
        struct.unpack_from("<H", raw, usa_off + 2 * (index + 1))[0])

position = struct.unpack_from("<H", raw, 0x14)[0]
while position + 16 <= rsize:
    kind = struct.unpack_from("<I", raw, position)[0]
    if kind == 0xFFFFFFFF:
        print("fim dos atributos em", position)
        break
    length = struct.unpack_from("<I", raw, position + 4)[0]
    non_resident = raw[position + 8]
    print("atributo 0x%02x len=%u nao_residente=%u" % (kind, length,
        non_resident))
    if non_resident and kind == 0x80:
        runs_off = struct.unpack_from("<H", raw, position + 0x20)[0]
        runs = raw[position + runs_off:position + length]
        print("  runs_offset", runs_off, "bytes:", runs.hex())
        print("  first_vcn", struct.unpack_from("<Q", raw, position + 0x10)[0],
            "last_vcn", struct.unpack_from("<Q", raw, position + 0x18)[0])
        print("  allocated", struct.unpack_from("<Q", raw, position + 0x28)[0],
            "data", struct.unpack_from("<Q", raw, position + 0x30)[0],
            "inicializado", struct.unpack_from("<Q", raw, position + 0x38)[0])
        index, lcn, out = 0, 0, []
        while index < len(runs) and runs[index]:
            header = runs[index]
            index += 1
            length_bytes, offset_bytes = header & 0x0F, header >> 4
            clusters = int.from_bytes(runs[index:index + length_bytes],
                "little")
            index += length_bytes
            delta = int.from_bytes(runs[index:index + offset_bytes],
                "little", signed=True) if offset_bytes else 0
            index += offset_bytes
            lcn += delta
            out.append((clusters, lcn))
        print("  descodificado (clusters, lcn):", out)
    position += length
