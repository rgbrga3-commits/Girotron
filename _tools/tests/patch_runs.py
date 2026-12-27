#!/usr/bin/env python3
"""Substitui o runlist do $DATA de um registo (para experimentar codificacoes).

Uso: patch_runs.py <imagem> <registo> <bytes em hex>
Exemplo: patch_runs.py x.img 17 "22 2c 01 5b 00 22 c8 00 5d 01"
"""
import struct
import sys

path, number, hexbytes = sys.argv[1], int(sys.argv[2]), sys.argv[3]
runs = bytes.fromhex(hexbytes)
if not runs or runs[-1] != 0:
    runs += b"\x00"

with open(path, "r+b") as stream:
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

    base = mft_lcn * cluster + number * rsize
    stream.seek(base)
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
        if kind == 0x80 and raw[position + 9] == 0 and raw[position + 8]:
            runs_off = struct.unpack_from("<H", raw, position + 0x20)[0]
            room = length - runs_off
            print("atributo em %d, comprimento %d, runlist em %d (espaco %d)" %
                (position, length, runs_off, room))
            print("antes:", raw[position + runs_off:position + length].hex(" "))
            if len(runs) > room:
                print("nao cabe: precisa %d bytes" % len(runs))
                sys.exit(1)
            raw[position + runs_off:position + length] = (
                runs + bytes(length - runs_off - len(runs)))
            print("depois:", raw[position + runs_off:
                position + runs_off + len(runs)].hex(" "))
            break
        position += length
    else:
        print("atributo $DATA non-residente nao encontrado")
        sys.exit(1)

    # Voltar a aplicar as fixups: guardar as caudas e meter a assinatura.
    sequence = struct.unpack_from("<H", raw, usa_off)[0]
    for index in range(usa_cnt - 1):
        tail = (index + 1) * 512 - 2
        struct.pack_into("<H", raw, usa_off + 2 * (index + 1),
            struct.unpack_from("<H", raw, tail)[0])
        struct.pack_into("<H", raw, tail, sequence)

    stream.seek(base)
    stream.write(raw)
print("gravado")