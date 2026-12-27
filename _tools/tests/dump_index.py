#!/usr/bin/env python3
"""Despeja o indice de uma pasta (raiz por omissao): $INDEX_ROOT e cada INDX.

Uso: dump_index.py <imagem> [registo-da-pasta]
"""
import struct
import sys

path = sys.argv[1]
directory = int(sys.argv[2]) if len(sys.argv) > 2 else 5

with open(path, "rb") as stream:
    boot = stream.read(512)
    bytes_per_sector = struct.unpack_from("<H", boot, 0x0B)[0]
    sectors = boot[0x0D]
    cluster = bytes_per_sector * sectors
    mft_lcn = struct.unpack_from("<Q", boot, 0x30)[0]
    total_sectors = struct.unpack_from("<Q", boot, 0x28)[0]
    count = boot[0x40]
    if count > 127:
        count -= 256
    record_size = count * cluster if count > 0 else (1 << -count if count < 0
        else 1024)
    count = boot[0x44]
    if count > 127:
        count -= 256
    index_size = count * cluster if count > 0 else (1 << -count if count < 0
        else 4096)
    stream.seek(0)
    image = stream.read()

MFT = mft_lcn * cluster


def fixups(block):
    out = bytearray(block)
    usa_off = struct.unpack_from("<H", out, 4)[0]
    usa_cnt = struct.unpack_from("<H", out, 6)[0]
    for index in range(usa_cnt - 1):
        tail = (index + 1) * 512 - 2
        struct.pack_into("<H", out, tail,
            struct.unpack_from("<H", out, usa_off + 2 * (index + 1))[0])
    return out


def record(number):
    off = MFT + number * record_size
    block = image[off:off + record_size]
    return fixups(block) if block[:4] == b"FILE" else None


def attributes(rec):
    position = struct.unpack_from("<H", rec, 0x14)[0]
    while position + 16 <= len(rec):
        kind = struct.unpack_from("<I", rec, position)[0]
        if kind == 0xFFFFFFFF:
            return
        length = struct.unpack_from("<I", rec, position + 4)[0]
        non_resident = rec[position + 8]
        name_len = rec[position + 9]
        name = ""
        if name_len:
            name_off = struct.unpack_from("<H", rec, position + 0x0A)[0]
            name = rec[position + name_off:
                position + name_off + name_len * 2].decode("utf-16le")
        if non_resident:
            value = None
        else:
            value_length = struct.unpack_from("<I", rec, position + 0x10)[0]
            value_offset = struct.unpack_from("<H", rec, position + 0x14)[0]
            value = rec[position + value_offset:
                position + value_offset + value_length]
        yield kind, name, non_resident, value, rec[position:position + length]
        position += length


def runs_of(block):
    runs_off = struct.unpack_from("<H", block, 0x20)[0]
    runs = block[runs_off:struct.unpack_from("<I", block, 4)[0]]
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
        lcn = lcn + delta if ob else lcn
        out.append((clusters, lcn))
    return out


def walks(block, base, label):
    index_offset = struct.unpack_from("<I", block, base)[0]
    used = struct.unpack_from("<I", block, base + 4)[0]
    flags = struct.unpack_from("<I", block, base + 0x0C)[0]
    print("  %s: indexOffset=%u usado=%u flags=0x%x" % (label, index_offset,
        used, flags))
    position = base + index_offset
    while position + 0x10 <= base + used:
        length = struct.unpack_from("<H", block, position + 8)[0]
        key_length = struct.unpack_from("<H", block, position + 0x0A)[0]
        entry_flags = struct.unpack_from("<H", block, position + 0x0C)[0]
        ref = struct.unpack_from("<Q", block, position)[0]
        name_len = block[position + 0x10 + 0x40]
        name = block[position + 0x10 + 0x42:
            position + 0x10 + 0x42 + name_len * 2].decode("utf-16le")
        child = ""
        if entry_flags & 1:
            child = " sub-no-VCN=%u" % struct.unpack_from("<Q", block,
                position + length - 8)[0]
        print("    len=%-4u key=%-4u flags=0x%04x ref=%u seq=%u nome=%r%s" %
            (length, key_length, entry_flags, ref & 0xFFFFFFFFFFFF,
                ref >> 48, name, child))
        if length == 0:
            break
        position += length
        if entry_flags & 2:
            break


rec = record(directory)
if rec is None:
    print("registo", directory, "ilegivel")
    sys.exit(1)
print("registo %d: seq=%u" % (directory,
    struct.unpack_from("<H", rec, 0x10)[0]))
index_runs = None
for kind, name, non_resident, value, raw in attributes(rec):
    if kind == 0x90:
        print("$INDEX_ROOT (%s):" % name)
        walks(value, 0x10, "raiz")
    if kind == 0xA0:
        index_runs = runs_of(raw)
        print("$INDEX_ALLOCATION (%s): corridas %s" % (name, index_runs))
if index_runs:
    for clusters, lcn in index_runs:
        for step in range(clusters):
            off = (lcn + step) * cluster
            block = image[off:off + index_size]
            if block[:4] != b"INDX":
                continue
            block = fixups(block)
            vcn = struct.unpack_from("<Q", block, 0x10)[0]
            print("INDX VCN=%u (lcn %u):" % (vcn, lcn + step))
            walks(block, 0x18, "folha")
