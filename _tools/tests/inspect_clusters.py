#!/usr/bin/env python3
"""Inspeciona clusters de uma imagem NTFS: bits do $Bitmap e dados crus.

Uso: inspect_clusters.py <imagem> <lcn> [lcn...]
"""
import struct
import sys

path = sys.argv[1]
lcns = [int(x) for x in sys.argv[2:]]

with open(path, "rb") as stream:
    boot = stream.read(512)
    bps = struct.unpack_from("<H", boot, 0x0B)[0]
    spc = boot[0x0D]
    cluster = bps * spc
    mft_lcn = struct.unpack_from("<Q", boot, 0x30)[0]
    total = struct.unpack_from("<Q", boot, 0x28)[0]

    # $Bitmap = registo 6: ler o $DATA (non-residente ou residente)
    rsize_count = boot[0x40]
    if rsize_count > 127:
        rsize_count -= 256
    rsize = (rsize_count * cluster if rsize_count > 0
             else (1 << -rsize_count) if rsize_count < 0 else 1024)
    stream.seek(mft_lcn * cluster + 6 * rsize)
    raw = bytearray(stream.read(rsize))
    usa_off = struct.unpack_from("<H", raw, 4)[0]
    usa_cnt = struct.unpack_from("<H", raw, 6)[0]
    for index in range(usa_cnt - 1):
        tail = (index + 1) * 512 - 2
        struct.pack_into("<H", raw, tail,
            struct.unpack_from("<H", raw, usa_off + 2 * (index + 1))[0])

    position = struct.unpack_from("<H", raw, 0x14)[0]
    bitmap = None
    bitmap_lcn = None
    while position + 16 <= rsize:
        kind = struct.unpack_from("<I", raw, position)[0]
        if kind == 0xFFFFFFFF:
            break
        length = struct.unpack_from("<I", raw, position + 4)[0]
        non_resident = raw[position + 8]
        name_len = raw[position + 9]
        if kind == 0x80 and name_len == 0:
            if non_resident:
                runs_off = struct.unpack_from("<H", raw, position + 0x20)[0]
                runs = raw[position + runs_off:position + length]
                print("$Bitmap runs:", runs.hex())
                index, lcn = 0, 0
                while index < len(runs) and runs[index]:
                    header = runs[index]
                    index += 1
                    lb, ob = header & 0x0F, header >> 4
                    clusters = int.from_bytes(runs[index:index + lb], "little")
                    index += lb
                    delta = int.from_bytes(runs[index:index + ob], "little",
                        signed=True) if ob else 0
                    index += ob
                    lcn += delta
                    print("  bitmap: %d clusters @ LCN %d" % (clusters, lcn))
                    if bitmap_lcn is None:
                        bitmap_lcn = lcn
            else:
                value_len = struct.unpack_from("<I", raw, position + 0x10)[0]
                value_off = struct.unpack_from("<H", raw, position + 0x14)[0]
                bitmap = raw[position + value_off:position + value_off +
                    value_len]
                print("$Bitmap residente, %d bytes" % value_len)
        position += length

    if bitmap is None:
        with open(path, "rb") as stream2:
            stream2.seek(0)
            # Ler o bitmap non-residente: primeiro bloco (1 cluster chega)
            stream2.seek(bitmap_lcn * cluster)
            bitmap = stream2.read(4096)

    print("total clusters:", total, "cluster:", cluster)
    for lcn in lcns:
        byte = lcn // 8
        bit = lcn % 8
        used = None
        if byte < len(bitmap):
            used = (bitmap[byte] >> bit) & 1
        with open(path, "rb") as stream3:
            stream3.seek(lcn * cluster)
            data = stream3.read(16)
        print("LCN %d: bitmap=%s dados=%s" % (lcn, used, data.hex(" ")))
