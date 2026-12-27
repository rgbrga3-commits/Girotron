#!/usr/bin/env python3
"""Despeja o $INDEX_ROOT ($I30) de um registo, em hex, para copiar o layout.

Uso: dump_index_root.py <imagem> <registo>
"""
import struct
import sys

path = sys.argv[1]
number = int(sys.argv[2])

with open(path, "rb") as stream:
    boot = stream.read(512)
    bps = struct.unpack_from("<H", boot, 0x0B)[0]
    spc = boot[0x0D]
    cluster = bps * spc
    mft_lcn = struct.unpack_from("<Q", boot, 0x30)[0]
    count = boot[0x40]
    if count > 127:
        count -= 256
    rsize = (count * cluster if count > 0 else
             (1 << -count) if count < 0 else 1024)
    stream.seek(mft_lcn * cluster + number * rsize)
    raw = bytearray(stream.read(rsize))

usa_off = struct.unpack_from("<H", raw, 4)[0]
usa_cnt = struct.unpack_from("<H", raw, 6)[0]
for index in range(usa_cnt - 1):
    tail = (index + 1) * 512 - 2
    struct.pack_into("<H", raw, tail,
        struct.unpack_from("<H", raw, usa_off + 2 * (index + 1))[0])

flags = struct.unpack_from("<H", raw, 0x16)[0]
print("registo %d: flags=0x%04x" % (number, flags))
position = struct.unpack_from("<H", raw, 0x14)[0]
while position + 16 <= rsize:
    kind = struct.unpack_from("<I", raw, position)[0]
    if kind == 0xFFFFFFFF:
        print("fim dos atributos em %d" % position)
        break
    length = struct.unpack_from("<I", raw, position + 4)[0]
    non_resident = raw[position + 8]
    name_len = raw[position + 9]
    print("atributo 0x%02x em %d len=%d nao_residente=%d nome_len=%d" %
        (kind, position, length, non_resident, name_len))
    if kind == 0x90 and not non_resident:
        value_len = struct.unpack_from("<I", raw, position + 0x10)[0]
        value_off = struct.unpack_from("<H", raw, position + 0x14)[0]
        value = raw[position + value_off:position + value_off + value_len]
        print("  valor do $INDEX_ROOT (%d bytes):" % value_len)
        for off in range(0, len(value), 16):
            chunk = value[off:off + 16]
            print("  %04x  %s" % (off, chunk.hex(" ")))
        print("  type=%d collation=%d block=%d clusters_per_block=%d" %
            (struct.unpack_from("<I", value, 0)[0],
             struct.unpack_from("<I", value, 4)[0],
             struct.unpack_from("<I", value, 8)[0],
             value[0x0C]))
        print("  indice: entries_offset=%d used=%d allocated=%d flags=%d" %
            (struct.unpack_from("<I", value, 0x10)[0],
             struct.unpack_from("<I", value, 0x14)[0],
             struct.unpack_from("<I", value, 0x18)[0],
             struct.unpack_from("<I", value, 0x1C)[0]))
    position += length