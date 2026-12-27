#!/usr/bin/env python3
"""Marca (ou limpa) o flag "dirty" do $Volume de uma imagem NTFS.

O bit 0 do $VOLUME_INFORMATION (atributo 0x70 do registo 3) fica posto quando o
Windows nao fecha em condicoes (desligar a forca, Fast Startup, hibernacao). Com
ele posto, o Eolita recusa montar o NTFS para escrita -- e e a causa numero um
de o F8 "nao fazer nada" num volume real.

Existe para os testes: o Test-Girotron-Ntfs.sh cria uma copia da imagem, marca
o volume como sujo e confirma que a biblioteca recusa com -EROFS e com o motivo
certo escrito em texto (gntfs_last_error).

Uso:
    python3 set_volume_dirty.py imagem.img            # marca como sujo
    python3 set_volume_dirty.py imagem.img --clear    # limpa o flag
    python3 set_volume_dirty.py imagem.img --show     # so mostra o estado
"""

import struct
import sys

VOLUME_RECORD = 3
ATTR_VOLUME_INFO = 0x70
ATTR_END = 0xFFFFFFFF


def geometry(data):
    bytes_per_sector = struct.unpack_from("<H", data, 0x0B)[0]
    sectors_per_cluster = data[0x0D]
    mft_lcn = struct.unpack_from("<Q", data, 0x30)[0]
    record_clusters = struct.unpack_from("<b", data, 0x40)[0]
    if bytes_per_sector == 0 or sectors_per_cluster == 0 or mft_lcn == 0:
        raise SystemExit("nao parece um volume NTFS (boot sector estranho)")
    cluster_bytes = bytes_per_sector * sectors_per_cluster
    if record_clusters > 0:
        record_bytes = cluster_bytes * record_clusters
    else:
        record_bytes = 1 << (-record_clusters)
    return cluster_bytes, mft_lcn, record_bytes


def volume_info_offset(data):
    """Devolve (inicio do registo, deslocamento do valor 0x70) na imagem."""
    cluster_bytes, mft_lcn, record_bytes = geometry(data)
    record_base = mft_lcn * cluster_bytes + VOLUME_RECORD * record_bytes
    record = data[record_base:record_base + record_bytes]
    if record[:4] != b"FILE":
        raise SystemExit("o registo de $Volume nao tem a assinatura FILE")
    cursor = struct.unpack_from("<H", record, 0x14)[0]
    limit = len(record)
    while cursor + 8 <= limit:
        attr_type = struct.unpack_from("<I", record, cursor)[0]
        if attr_type == ATTR_END:
            break
        length = struct.unpack_from("<I", record, cursor + 4)[0]
        if length < 0x18 or cursor + length > limit:
            raise SystemExit("atributo invalido no registo de $Volume")
        if attr_type == ATTR_VOLUME_INFO:
            non_resident = record[cursor + 8]
            if non_resident:
                raise SystemExit("$VOLUME_INFORMATION non-resident: invulgar")
            value_length = struct.unpack_from("<I", record, cursor + 0x10)[0]
            value_offset = struct.unpack_from("<H", record, cursor + 0x14)[0]
            if value_length < 12:
                raise SystemExit("valor de $VOLUME_INFORMATION curto demais")
            return record_base + cursor + value_offset
        cursor += length
    raise SystemExit("nao encontrei o atributo $VOLUME_INFORMATION (0x70)")


def main(argv):
    if len(argv) < 2:
        raise SystemExit(__doc__)
    path = argv[1]
    mode = argv[2] if len(argv) > 2 else "--set"
    with open(path, "r+b") as handle:
        data = bytearray(handle.read())
        value = volume_info_offset(data)
        flags = struct.unpack_from("<H", data, value + 10)[0]
        dirty = flags & 1
        print("volume %s: flag dirty = %d (valor 0x70 em 0x%x)"
              % (path, dirty, value))
        if mode == "--show":
            return 0
        if mode == "--clear":
            flags &= ~1
        elif mode == "--set":
            flags |= 1
        else:
            raise SystemExit("opcao desconhecida: %s" % mode)
        struct.pack_into("<H", data, value + 10, flags)
        # O valor vive no inicio do registo, longe das posicoes das fixups (o
        # ultimo par de bytes de cada setor), por isso nao ha USA para refazer.
        handle.seek(0)
        handle.write(bytes(data))
        print("volume %s: flag dirty passou a %d" % (path, flags & 1))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
