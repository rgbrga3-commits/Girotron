"""Conta zonas usadas no zmap de um MFS v3 (validacao antes/depois do patch)."""
import struct
import sys

for path in sys.argv[1:]:
    with open(path, "rb") as stream:
        stream.seek(1024)
        raw = stream.read(64)
        fields = struct.unpack_from("<IHHHHHHiIhHHB", raw, 0)
        zones = fields[8]
        imap_blocks = fields[2]
        zmap_blocks = fields[3]
        block_size = fields[11]
        zmap_start = 2 + imap_blocks
        stream.seek(zmap_start * block_size)
        bitmap = stream.read(zmap_blocks * block_size)
    used = sum(bin(byte).count("1") for byte in bitmap)
    print("{}: zonas={} zmap_start={} blocos_zmap={} bits_usados={} (fim={})"
          .format(path, zones, zmap_start, zmap_blocks, used,
                  "nenhum" if used else "-"))