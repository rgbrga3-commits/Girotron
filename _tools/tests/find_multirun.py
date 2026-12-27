#!/usr/bin/env python3
"""Procura ficheiros com mais de uma corrida ($DATA non-residente).

Serve para comparar o runlist que escrevemos com um escrito pelo ntfs-3g.

Uso: find_multirun.py <imagem> [maximo_de_registos]
"""
import struct
import sys

path = sys.argv[1]
limit = int(sys.argv[2]) if len(sys.argv) > 2 else 200


def decode_runs(data):
    index, lcn, out = 0, 0, []
    while index < len(data) and data[index]:
        header = data[index]
        index += 1
        length_bytes, offset_bytes = header & 0x0F, header >> 4
        if length_bytes == 0 or index + length_bytes + offset_bytes > len(data):
            return None
        clusters = int.from_bytes(data[index:index + length_bytes], "little")
        index += length_bytes
        delta = int.from_bytes(data[index:index + offset_bytes], "little",
            signed=True) if offset_bytes else 0
        index += offset_bytes
        lcn += delta
        out.append((clusters, lcn))
    return out


def decode_mapping_bytes(data):
    """Descodifica com a convencao alternativa (nibbles trocados), para
    confirmar qual delas o ntfs-3g escreve."""
    index, lcn, out = 0, 0, []
    while index < len(data) and data[index]:
        header = data[index]
        index += 1
        offset_bytes, length_bytes = header & 0x0F, header >> 4
        if length_bytes == 0 or index + length_bytes + offset_bytes > len(data):
            return None
        clusters = int.from_bytes(data[index:index + length_bytes], "little")
        index += length_bytes
        delta = int.from_bytes(data[index:index + offset_bytes], "little",
            signed=True) if offset_bytes else 0
        index += offset_bytes
        lcn += delta
        out.append((clusters, lcn))
    return out


def fixups(raw):
    if raw[:4] != b"FILE":
        return None
    usa_off = struct.unpack_from("<H", raw, 4)[0]
    usa_cnt = struct.unpack_from("<H", raw, 6)[0]
    if usa_off + 2 * usa_cnt > len(raw):
        return None
    for index in range(usa_cnt - 1):
        tail = (index + 1) * 512 - 2
        if tail + 2 > len(raw):
            return None
        struct.pack_into("<H", raw, tail,
            struct.unpack_from("<H", raw, usa_off + 2 * (index + 1))[0])
    return raw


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

    stream.seek(mft_lcn * cluster)
    record = fixups(bytearray(stream.read(rsize)))
    position = struct.unpack_from("<H", record, 0x14)[0]
    runs, mft_clusters, total = None, 0, 0
    while position + 16 <= rsize:
        kind = struct.unpack_from("<I", record, position)[0]
        if kind == 0xFFFFFFFF:
            break
        length = struct.unpack_from("<I", record, position + 4)[0]
        if kind == 0x80 and record[position + 9] == 0 and record[position + 8]:
            runs_off = struct.unpack_from("<H", record, position + 0x20)[0]
            data = record[position + runs_off:position + length]
            runs = decode_runs(data)
            total = struct.unpack_from("<Q", record, position + 0x30)[0]
            mft_clusters = sum(x[0] for x in runs)
        position += length
    print("$MFT: %d clusters, %d bytes, corridas: %s" %
        (mft_clusters, total, runs))

    records = total // rsize
    found = 0
    for number in range(1, min(records, limit)):
        # Localizar o byte do registo seguindo as corridas do $MFT.
        offset = number * rsize
        vcn, within = offset // cluster, offset % cluster
        byte = None
        base = 0
        for clusters, lcn in runs:
            if lcn < 0:
                base += clusters
                continue
            if base <= vcn < base + clusters:
                byte = lcn * cluster + (vcn - base) * cluster + within
                break
            base += clusters
        if byte is None:
            continue
        stream.seek(byte)
        raw = fixups(bytearray(stream.read(rsize)))
        if raw is None:
            continue
        position = struct.unpack_from("<H", raw, 0x14)[0]
        while position + 16 <= rsize:
            kind = struct.unpack_from("<I", raw, position)[0]
            if kind == 0xFFFFFFFF:
                break
            length = struct.unpack_from("<I", raw, position + 4)[0]
            if kind == 0x30 and raw[position + 8] == 0:
                chars = raw[position + 0x10 + 0x40]
                name = raw[position + 0x10 + 0x42:
                    position + 0x10 + 0x42 + 2 * chars].decode("utf-16-le",
                        "replace")
            if kind == 0x80 and raw[position + 9] == 0 and raw[position + 8]:
                runs_off = struct.unpack_from("<H", raw, position + 0x20)[0]
                data = raw[position + runs_off:position + length]
                decoded = decode_runs(data)
                if decoded is not None and len(decoded) > 1:
                    print("registo %d: %s" % (number, repr(name)))
                    print("  bytes: %s" % data.hex(" "))
                    print("  A (offset alto): %s" % decoded)
                    print("  B (comprimento alto): %s" %
                        decode_mapping_bytes(data))
                    found += 1
            position += length
    print("ficheiros com >1 corrida:", found)
