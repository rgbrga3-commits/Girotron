#!/usr/bin/env python3
"""Mostra os intervalos de clusters marcados no $Bitmap (registo 6).

Uso: dump_bitmap.py <imagem> [lcn_minimo lcn_maximo]
"""
import struct
import sys

path = sys.argv[1]
low = int(sys.argv[2]) if len(sys.argv) > 2 else 0
high = int(sys.argv[3]) if len(sys.argv) > 3 else 1 << 30


def read_attr(stream, lcn, cluster, rsize, number):
    stream.seek(lcn * cluster + number * rsize)
    raw = bytearray(stream.read(rsize))
    usa_off = struct.unpack_from("<H", raw, 4)[0]
    usa_cnt = struct.unpack_from("<H", raw, 6)[0]
    for index in range(usa_cnt - 1):
        tail = (index + 1) * 512 - 2
        struct.pack_into("<H", raw, tail,
            struct.unpack_from("<H", raw, usa_off + 2 * (index + 1))[0])
    position = struct.unpack_from("<H", raw, 0x14)[0]
    while position + 16 <= rsize:
        kind = struct.unpack_from("<I", raw, position)[0]
        if kind == 0xFFFFFFFF:
            break
        length = struct.unpack_from("<I", raw, position + 4)[0]
        if kind == 0x80 and raw[position + 9] == 0:
            if raw[position + 8]:
                runs_off = struct.unpack_from("<H", raw, position + 0x20)[0]
                value = raw[position + runs_off:position + length]
                return ("non", value, struct.unpack_from("<Q", raw,
                    position + 0x30)[0])
            value_len = struct.unpack_from("<I", raw, position + 0x10)[0]
            value_off = struct.unpack_from("<H", raw, position + 0x14)[0]
            return ("res", raw[position + value_off:position + value_off +
                value_len], value_len)
        position += length
    return (None, None, 0)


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

    kind, runs, data_size = read_attr(stream, mft_lcn, cluster, rsize, 6)
    print("$Bitmap: %s data_size=%d" % (kind, data_size))
    if kind == "non":
        index, lcn, out = 0, 0, []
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
            out.append((clusters, lcn))
        print("  corridas do bitmap:", out)
        bitmap = bytearray()
        for clusters, lcn in out:
            stream.seek(lcn * cluster)
            bitmap += stream.read(clusters * cluster)
    else:
        bitmap = bytearray(runs)

    bits = min(len(bitmap) * 8, high + 1)
    spans = []
    start = None
    for lcn in range(min(low, bits), bits):
        used = (bitmap[lcn // 8] >> (lcn % 8)) & 1
        if used and start is None:
            start = lcn
        elif not used and start is not None:
            spans.append((start, lcn - 1))
            start = None
    if start is not None:
        spans.append((start, bits - 1))
    print("intervalos usados em [%d,%d]:" % (low, bits - 1))
    for first, last in spans:
        print("  %d..%d (%d clusters)" % (first, last, last - first + 1))
