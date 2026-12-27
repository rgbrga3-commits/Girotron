"""Forense crua ao pendrive HDC/boot-log: MBR, particoes e cabecalhos dos slots.

Le o ficheiro da pen (imagem crua do dispositivo) e mostra:
  - a tabela de particoes do MBR (tipo, LBA inicial, setores);
  - para cada particao, os primeiros bytes (hexdump);
  - para particoes 0xDA (HDC) e 0xDB (boot log) o cabecalho de cada slot,
    com a geracao e o CRC, que provam (ou nao) que ja houve escrita crua.
"""
import struct
import sys

STICK = (r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools"
         r"\test-results\girotron-usb-hdc-log-stick.img")
SECTOR = 512
SLOT_MAGIC = b"GTLGSLT1"
SLOT_SECTORS = 8192          # BOOTLOG_PARTITION_SECTORS 16384 / 2 slots
PARTITION_SECTORS = 16384
TYPES = {0xDA: "HDC", 0xDB: "boot log"}

path = sys.argv[1] if len(sys.argv) > 1 else STICK
with open(path, "rb") as handle:
    mbr = handle.read(SECTOR)
    print("%s  (%d bytes)" % (path, handle.seek(0, 2) or 0))
    print("assinatura MBR: %s" % mbr[510:512].hex())
    for index in range(4):
        entry = mbr[446 + index * 16:446 + index * 16 + 16]
        if len(entry) < 16 or entry[4] == 0:
            continue
        lba = struct.unpack_from("<I", entry, 8)[0]
        sectors = struct.unpack_from("<I", entry, 12)[0]
        kind = TYPES.get(entry[4], "0x%02x" % entry[4])
        print("particao %d: status=0x%02x tipo=%s lba=%d setores=%d end=%d"
              % (index + 1, entry[0], kind, lba, sectors, lba + sectors))
        handle.seek(lba * SECTOR)
        head = handle.read(64)
        print("  inicio: %s" % head.hex())
        if entry[4] == 0xDA:
            marker = head[:8]
            print("  marcador HDC=%r" % marker)
        if entry[4] != 0xDB:
            continue
        handle.seek(lba * SECTOR + SECTOR)
        marker = handle.read(64)
        print("  marcador da particao: %s | %r" % (marker.hex(), marker[:8]))
        for slot in range(2):
            offset = (lba + 1 + slot * SLOT_SECTORS) * SECTOR
            handle.seek(offset)
            header = handle.read(32)
            magic = header[:8]
            version, generation, length, crc = struct.unpack_from(
                "<IIII", header, 8)
            print("  slot %d @ setor %d: magic=%r versao=%u geracao=%u "
                  "bytes=%u crc=0x%08x"
                  % (slot, lba + 1 + slot * SLOT_SECTORS, magic, version,
                     generation, length, crc))
        # Primeiros bytes do payload do slot 0 (deve comecar com o log).
        handle.seek((lba + 1 + 1) * SECTOR)
        payload = handle.read(96)
        printable = "".join(chr(b) if 32 <= b < 127 else "."
                            for b in payload)
        print("  payload slot 0: %s" % printable)
