#!/usr/bin/env python3
"""Le e edita ficheiros dentro de uma RAM-root (root.mfs) do GiroTron.

MFS v3 (MINIX 3.3): blocos de 1 KiB, superbloco no bloco 1, inode table logo
apos os mapas de bits de inodes e de zonas, inodes de 64 bytes (7 zonas diretas
mais simples/duplo/triplo indireto) e entradas de diretorio de 64 bytes
(`d_ino` de 4 bytes + 60 de nome).

Uso:

    python3 Patch-GiroTron-RamRootFile.py --info <root.mfs> [caminho]
    python3 Patch-GiroTron-RamRootFile.py --replace <root.mfs> <caminho> \\
        <novo-ficheiro> <root-de-saida>

No `--replace` o ficheiro novo pode ser maior ou menor que o antigo: as zonas de
dados sao reutilizadas quando ja existem e as que faltam sao alocadas no mapa de
bits de zonas (zmap), que e atualizado em conjunto com a inode (`i_size` e
`i_zone`). Quando encolhe, as zonas sobrantes sao libertadas. Nada mais da
RAM-root e tocado.
"""
import os
import shutil
import struct
import sys
from pathlib import Path

BLOCK = 1024
INODE_SIZE = 64
DIRENT_SIZE = 64
DIRECT_ZONES = 7
ZONE_SIZE = 4
V3_MAGIC = 0x4D5A
SUPERBLOCK_OFFSET = 1024
ROOT_INO = 1
S_IFDIR = 0x4000
S_IFREG = 0x8000


def read_super(stream):
    global BLOCK
    stream.seek(SUPERBLOCK_OFFSET)
    raw = stream.read(64)
    # struct super_block (V3), so os campos que ficam em disco:
    #   u32 s_ninodes; u16 s_nzones; u16 s_imap_blocks; u16 s_zmap_blocks;
    #   u16 s_firstdatazone_old; u16 s_log_zone_size; u16 s_flags;
    #   i32 s_max_size; u32 s_zones; i16 s_magic; u16 s_pad2;
    #   u16 s_block_size; u8 s_disk_version;
    fields = struct.unpack_from("<IHHHHHHiIhHHB", raw, 0)
    super_block = {
        "ninodes": fields[0],
        "imap_blocks": fields[2],
        "zmap_blocks": fields[3],
        "log_zone_size": fields[5],
        "max_size": fields[7],
        "zones": fields[8],
        "magic": fields[9] & 0xFFFF,
        "block_size": fields[11],
        "disk_version": fields[12],
    }
    if super_block["magic"] != V3_MAGIC:
        raise ValueError("magic MFS inesperado: 0x{:04x} (esperado 0x{:04x})"
                         .format(super_block["magic"], V3_MAGIC))
    if super_block["block_size"] not in (1024, 2048, 4096):
        raise ValueError("bloco de {} bytes (nao suportado)"
                         .format(super_block["block_size"]))
    # O MFS desta imagem usa blocos de 4096 bytes: o tamanho tem de vir do
    # superbloco, nao de uma constante.
    global BLOCK
    BLOCK = super_block["block_size"]
    super_block["inode_table_block"] = (
        2 + super_block["imap_blocks"] + super_block["zmap_blocks"])
    inode_blocks = ((super_block["ninodes"] + BLOCK // INODE_SIZE - 1) //
                    (BLOCK // INODE_SIZE))
    super_block["firstdatazone"] = (
        super_block["inode_table_block"] + inode_blocks)
    return super_block


def read_inode(stream, super_block, ino):
    stream.seek(super_block["inode_table_block"] * BLOCK +
                (ino - 1) * INODE_SIZE)
    raw = stream.read(INODE_SIZE)
    mode, nlinks, uid, gid = struct.unpack_from("<HHHH", raw, 0)
    size = struct.unpack_from("<I", raw, 8)[0]
    zones = list(struct.unpack_from("<10I", raw, 24))
    return {
        "ino": ino,
        "mode": mode,
        "nlinks": nlinks,
        "uid": uid,
        "gid": gid,
        "size": size,
        "zones": zones,
    }


def read_block(stream, block):
    stream.seek(block * BLOCK)
    return stream.read(BLOCK)


def logical_zone(stream, super_block, inode, index, cache):
    """Zona fisica do bloco logico `index` do ficheiro (0 se nao existir)."""
    entries = BLOCK // ZONE_SIZE
    if index < DIRECT_ZONES:
        return inode["zones"][index]
    if inode["zones"][7] == 0:
        return 0
    if "single" in cache:
        single = cache["single"]
    else:
        single = read_block(stream, inode["zones"][7])
        cache["single"] = single
    index -= DIRECT_ZONES
    if index < entries:
        return struct.unpack_from("<I", single, index * ZONE_SIZE)[0]
    index -= entries
    if index >= entries * entries:
        raise ValueError("bloco logico fora do alcance (triplo indireto)")
    if inode["zones"][8] == 0:
        return 0
    if "double" in cache:
        double = cache["double"]
    else:
        double = read_block(stream, inode["zones"][8])
        cache["double"] = double
    outer, inner = divmod(index, entries)
    middle = struct.unpack_from("<I", double, outer * ZONE_SIZE)[0]
    if middle == 0:
        return 0
    if middle in cache:
        leaf = cache[middle]
    else:
        leaf = read_block(stream, middle)
        cache[middle] = leaf
    return struct.unpack_from("<I", leaf, inner * ZONE_SIZE)[0]


def read_file(stream, super_block, inode):
    cache = {}
    chunks = []
    remaining = inode["size"]
    index = 0
    while remaining > 0:
        zone = logical_zone(stream, super_block, inode, index, cache)
        chunks.append(b"\0" * BLOCK if zone == 0 else read_block(stream, zone))
        remaining -= BLOCK
        index += 1
    return b"".join(chunks)[:inode["size"]]


def list_dir(stream, super_block, inode):
    data = read_file(stream, super_block, inode)
    entries = []
    for offset in range(0, len(data) - DIRENT_SIZE + 1, DIRENT_SIZE):
        ino = struct.unpack_from("<I", data, offset)[0]
        name = data[offset + 4:offset + DIRENT_SIZE].split(b"\0", 1)[0]
        if ino != 0 and name not in (b"", b".", b".."):
            entries.append((ino, name.decode("latin-1")))
    return entries


def resolve(stream, super_block, path):
    inode = read_inode(stream, super_block, ROOT_INO)
    walked = []
    for part in [p for p in path.strip("/").split("/") if p]:
        if not inode["mode"] & S_IFDIR:
            raise ValueError("{} nao e diretorio".format("/".join(walked)))
        for ino, name in list_dir(stream, super_block, inode):
            if name == part:
                walked.append(name)
                inode = read_inode(stream, super_block, ino)
                break
        else:
            raise ValueError("nao encontrado: {}".format(path))
    return inode


class ZoneAllocator:
    """Mapa de bits de zonas (zmap) em memoria, com alocacao e libertacao."""

    def __init__(self, stream, super_block):
        self.super_block = super_block
        self.first_block = (super_block["inode_table_block"] -
                            super_block["zmap_blocks"])
        stream.seek(self.first_block * BLOCK)
        self.bitmap = bytearray(
            stream.read(super_block["zmap_blocks"] * BLOCK))
        self.cursor = super_block["firstdatazone"]

    def _bit(self, zone):
        """Indice do bit no zmap: z - (firstdatazone - 1), como no cache.c."""
        return zone - (self.super_block["firstdatazone"] - 1)

    def is_used(self, zone):
        bit = self._bit(zone)
        return bool(self.bitmap[bit >> 3] & (1 << (bit & 7)))

    def allocate(self):
        while self.cursor < self.super_block["zones"]:
            zone = self.cursor
            self.cursor += 1
            if not self.is_used(zone):
                bit = self._bit(zone)
                self.bitmap[bit >> 3] |= (1 << (bit & 7))
                return zone
        raise ValueError("zmap sem zonas livres")

    def release(self, zone):
        bit = self._bit(zone)
        self.bitmap[bit >> 3] &= (~(1 << (bit & 7))) & 0xFF

    def flush(self, stream):
        stream.seek(self.first_block * BLOCK)
        stream.write(bytes(self.bitmap))


def write_inode(stream, super_block, inode, size, zones):
    """Atualiza `i_size` e `i_zone[10]` da inode no disco."""
    offset = (super_block["inode_table_block"] * BLOCK +
              (inode["ino"] - 1) * INODE_SIZE)
    stream.seek(offset)
    raw = bytearray(stream.read(INODE_SIZE))
    struct.pack_into("<I", raw, 8, size)
    struct.pack_into("<10I", raw, 24, *zones)
    stream.seek(offset)
    stream.write(bytes(raw))


def write_file(stream, super_block, inode, payload, allocator):
    """Escreve `payload` no ficheiro, alocando as zonas que faltarem.

    Devolve a nova lista de zonas da inode (10 entradas, como `i_zone`).
    """
    direct = DIRECT_ZONES
    per_block = BLOCK // ZONE_SIZE
    new_blocks = (len(payload) + BLOCK - 1) // BLOCK
    old_blocks = (inode["size"] + BLOCK - 1) // BLOCK
    if new_blocks > direct + per_block + per_block * per_block:
        raise ValueError("ficheiro demasiado grande (exigia triplo indireto)")
    zones = list(inode["zones"])
    blocks = {}

    def block_data(number):
        if number not in blocks:
            blocks[number] = bytearray(read_block(stream, number))
        return blocks[number]

    def locate(index, create):
        """(contentor, indice) da entrada do bloco logico `index`."""
        if index < direct:
            return "inode", index
        index -= direct
        if index < per_block:
            if zones[7] == 0:
                if not create:
                    return None
                zones[7] = allocator.allocate()
                blocks[zones[7]] = bytearray(BLOCK)
            block_data(zones[7])
            return zones[7], index
        index -= per_block
        if index < per_block * per_block:
            if zones[8] == 0:
                if not create:
                    return None
                zones[8] = allocator.allocate()
                blocks[zones[8]] = bytearray(BLOCK)
            outer, inner = divmod(index, per_block)
            parent = block_data(zones[8])
            middle = struct.unpack_from("<I", parent, outer * ZONE_SIZE)[0]
            if middle == 0:
                if not create:
                    return None
                middle = allocator.allocate()
                struct.pack_into("<I", parent, outer * ZONE_SIZE, middle)
                blocks[middle] = bytearray(BLOCK)
            block_data(middle)
            return middle, inner
        raise ValueError("bloco logico {} fora do alcance".format(index))

    def get_zone(index):
        place = locate(index, False)
        if place is None:
            return 0
        container, slot = place
        if container == "inode":
            return zones[slot]
        return struct.unpack_from("<I", blocks[container],
                                  slot * ZONE_SIZE)[0]

    def set_zone(index, zone):
        container, slot = locate(index, True)
        if container == "inode":
            zones[slot] = zone
        else:
            struct.pack_into("<I", blocks[container], slot * ZONE_SIZE, zone)

    for index in range(new_blocks):
        zone = get_zone(index)
        if zone == 0:
            zone = allocator.allocate()
            set_zone(index, zone)
        stream.seek(zone * BLOCK)
        stream.write(payload[index * BLOCK:(index + 1) * BLOCK])
    for index in range(new_blocks, old_blocks):
        zone = get_zone(index)
        if zone:
            allocator.release(zone)
            set_zone(index, 0)
    for number, data in blocks.items():
        stream.seek(number * BLOCK)
        stream.write(bytes(data))
    write_inode(stream, super_block, inode, len(payload), zones)
    return zones


def info(path, target):
    with open(path, "rb") as stream:
        super_block = read_super(stream)
        print("root.mfs: {} bytes".format(Path(path).stat().st_size))
        print("  bloco        : {} bytes".format(super_block["block_size"]))
        print("  magic        : 0x{:04x}".format(super_block["magic"]))
        print("  inodes       : {}".format(super_block["ninodes"]))
        print("  zonas        : {}".format(super_block["zones"]))
        print("  imap/zmap    : {} / {} blocos".format(
            super_block["imap_blocks"], super_block["zmap_blocks"]))
        print("  inode table  : bloco {}".format(
            super_block["inode_table_block"]))
        print("  1. zona dados: bloco {}".format(
            super_block["firstdatazone"]))
        print("  versao disco : {}".format(super_block["disk_version"]))
        root = read_inode(stream, super_block, ROOT_INO)
        print("  raiz         : inode {} modo 0o{:o}".format(
            root["ino"], root["mode"]))
        for ino, name in sorted(list_dir(stream, super_block, root)):
            print("    /{:<16} inode {}".format(name, ino))
        inode = resolve(stream, super_block, target)
        blocks = (inode["size"] + BLOCK - 1) // BLOCK
        print("  {} -> inode {} modo 0o{:o} tamanho {} ({} blocos)".format(
            target, inode["ino"], inode["mode"], inode["size"], blocks))
    return 0


def replace(root_path, target, new_file, output):
    payload = Path(new_file).read_bytes()
    shutil.copyfile(root_path, output)
    with open(output, "r+b") as stream:
        super_block = read_super(stream)
        inode = resolve(stream, super_block, target)
        if not inode["mode"] & S_IFREG:
            raise ValueError("{} nao e ficheiro normal".format(target))
        print("{}: inode {} tamanho {} -> novo {}".format(
            target, inode["ino"], inode["size"], len(payload)))
        allocator = ZoneAllocator(stream, super_block)
        write_file(stream, super_block, inode, payload, allocator)
        allocator.flush(stream)
        stream.flush()
        os.fsync(stream.fileno())
        # Verificacao: reler o ficheiro e comparar com o que foi escrito.
        super_block = read_super(stream)
        check = read_file(stream, super_block, resolve(
            stream, super_block, target))
    if check != payload:
        raise ValueError("verificacao falhou: o ficheiro lido difere")
    print("verificado: {} bytes iguais no ramroot de saida".format(
        len(payload)))
    print("escrito: {}".format(output))
    return 0


def rename_entry(root_path, old, new, output):
    """Muda o nome de uma entrada de diretorio (reutiliza a mesma inode).

    Criar inodes novas na RAM-root nao e visivel para o MFS em execucao
    (experimentado: a entrada aparece mas com 0 bytes), pelo que a forma
    segura de acrescentar um ficheiro ao ramroot de uma imagem e reutilizar
    uma inode existente e dar-lhe o nome pretendido.
    """
    new_name = new.encode("latin-1")
    if len(new_name) >= DIRENT_SIZE - 4:
        raise ValueError("nome demasiado longo: " + new)
    old = old.strip("/")
    directory, name = old.rsplit("/", 1)
    shutil.copyfile(root_path, output)
    with open(output, "r+b") as stream:
        super_block = read_super(stream)
        parent = resolve(stream, super_block, directory)
        blocks = (parent["size"] + BLOCK - 1) // BLOCK
        for index in range(blocks):
            zone = parent["zones"][index]
            if zone == 0:
                continue
            stream.seek(zone * BLOCK)
            data = bytearray(read_block(stream, zone))
            for offset in range(0, BLOCK, DIRENT_SIZE):
                if struct.unpack_from("<I", data, offset)[0] == 0:
                    continue
                entry = data[offset + 4:offset + DIRENT_SIZE].split(
                    b"\0", 1)[0].decode("latin-1")
                if entry == name:
                    data[offset + 4:offset + DIRENT_SIZE] = new_name.ljust(
                        DIRENT_SIZE - 4, b"\0")
                    stream.seek(zone * BLOCK)
                    stream.write(bytes(data))
                    stream.flush()
                    os.fsync(stream.fileno())
                    print("renomeado: {} -> {} (inode {})".format(
                        old, directory + "/" + new,
                        struct.unpack_from("<I",
                                           data, offset)[0]))
                    print("escrito: {}".format(output))
                    return 0
        raise ValueError("entrada nao encontrada: " + old)


def dump(root_path, target, output):
    """Extrai um ficheiro da RAM-root para o disco."""
    with open(root_path, "rb") as stream:
        super_block = read_super(stream)
        inode = resolve(stream, super_block, target)
        data = read_file(stream, super_block, inode)
    Path(output).write_bytes(data)
    print("extraido: {} ({} bytes)".format(output, len(data)))
    return 0


class InodeAllocator:
    """Mapa de bits de inodes (imap), imediatamente antes do zmap."""

    def __init__(self, stream, super_block):
        self.super_block = super_block
        self.first_block = (super_block["inode_table_block"] -
                            super_block["zmap_blocks"] -
                            super_block["imap_blocks"])
        stream.seek(self.first_block * BLOCK)
        self.bitmap = bytearray(
            stream.read(super_block["imap_blocks"] * BLOCK))

    def allocate(self):
        # No MFS do MINIX o bit do imap E' o proprio numero do inode
        # (inode.c: inumb = (int) b; super.c: map_bits = s_ninodes + 1).
        # O bit 0 e' reservado (NO_BIT), por isso comeca em 1.
        for ino in range(1, self.super_block["ninodes"] + 1):
            bit = ino
            if not (self.bitmap[bit >> 3] & (1 << (bit & 7))):
                self.bitmap[bit >> 3] |= 1 << (bit & 7)
                return ino
        raise ValueError("sem inodes livres na RAM-root")

    def flush(self, stream):
        stream.seek(self.first_block * BLOCK)
        stream.write(bytes(self.bitmap))


def write_new_inode(stream, super_block, ino, mode, uid, gid, size, zones):
    """Escreve uma inode completa (64 bytes) na tabela de inodes."""
    offset = super_block["inode_table_block"] * BLOCK + (ino - 1) * INODE_SIZE
    raw = bytearray(INODE_SIZE)
    struct.pack_into("<HHHH", raw, 0, mode, 1, uid, gid)
    struct.pack_into("<I", raw, 8, size)
    struct.pack_into("<III", raw, 12, 0, 0, 0)
    struct.pack_into("<10I", raw, 24, *zones)
    stream.seek(offset)
    stream.write(bytes(raw))


def add_dirent(stream, super_block, parent, name, ino, allocator):
    """Acrescenta `name` -> `ino` ao diretorio `parent` (expande se preciso)."""
    encoded = name.encode("latin-1")
    if len(encoded) >= DIRENT_SIZE - 4:
        raise ValueError("nome demasiado longo: " + name)

    blocks = (parent["size"] + BLOCK - 1) // BLOCK
    for index in range(blocks):
        zone = parent["zones"][index] if index < DIRECT_ZONES else 0
        if zone == 0:
            raise ValueError("diretorio com zonas indiretas: nao suportado")
        stream.seek(zone * BLOCK)
        data = bytearray(read_block(stream, zone))
        # So entradas livres DENTRO do tamanho declarado do diretorio: as que
        # estao para alem do `i_size` nao sao vistas por quem le o diretorio
        # (foi esse o bug da primeira versao, que escrevia em offset >= size).
        limit = min(parent["size"] - index * BLOCK, BLOCK)
        for offset in range(0, limit - DIRENT_SIZE + 1, DIRENT_SIZE):
            if struct.unpack_from("<I", data, offset)[0] == 0:
                struct.pack_into("<I", data, offset, ino)
                data[offset + 4:offset + DIRENT_SIZE] = encoded.ljust(
                    DIRENT_SIZE - 4, b"\0")
                stream.seek(zone * BLOCK)
                stream.write(bytes(data))
                return

        # Ha espaco fisico no bloco mas fora do tamanho: crescer o i_size.
        if index == blocks - 1:
            offset = limit - (limit % DIRENT_SIZE)
            if offset + DIRENT_SIZE <= BLOCK and limit < BLOCK:
                struct.pack_into("<I", data, offset, ino)
                data[offset + 4:offset + DIRENT_SIZE] = encoded.ljust(
                    DIRENT_SIZE - 4, b"\0")
                stream.seek(zone * BLOCK)
                stream.write(bytes(data))
                write_inode(stream, super_block, parent,
                            parent["size"] + (offset + DIRENT_SIZE - limit),
                            list(parent["zones"]))
                return

    # Sem espaco: alocar um bloco novo no fim do diretorio.
    if blocks >= DIRECT_ZONES:
        raise ValueError("diretorio cheio de zonas diretas: nao suportado")
    zone = allocator.allocate()
    data = bytearray(BLOCK)
    struct.pack_into("<I", data, 0, ino)
    data[4:DIRENT_SIZE] = encoded.ljust(DIRENT_SIZE - 4, b"\0")
    stream.seek(zone * BLOCK)
    stream.write(bytes(data))
    zones = list(parent["zones"])
    zones[blocks] = zone
    write_inode(stream, super_block, parent, parent["size"] + DIRENT_SIZE, zones)


def add(root_path, target, new_file, output, mode=0o755, uid=0, gid=0):
    """Cria `target` (ficheiro novo) na RAM-root com o conteudo de `new_file`."""
    payload = Path(new_file).read_bytes()
    shutil.copyfile(root_path, output)
    with open(output, "r+b") as stream:
        super_block = read_super(stream)
        target = target.strip("/")
        if "/" not in target:
            raise ValueError("o caminho tem de incluir o diretorio")
        directory, name = target.rsplit("/", 1)
        parent = resolve(stream, super_block, directory)

        # Verificar que ainda nao existe.
        for ino, entry in list_dir(stream, super_block, parent):
            if entry == name:
                raise ValueError("{} ja existe (inode {})".format(
                    target, ino))

        inodes = InodeAllocator(stream, super_block)
        allocator = ZoneAllocator(stream, super_block)
        ino = inodes.allocate()
        fresh = {"ino": ino, "size": 0, "zones": [0] * 10}
        zones = write_file(stream, super_block, fresh, payload, allocator)
        write_new_inode(stream, super_block, ino, S_IFREG | (mode & 0o7777),
                        uid, gid, len(payload), zones)
        add_dirent(stream, super_block, parent, name, ino, allocator)
        inodes.flush(stream)
        allocator.flush(stream)
        stream.flush()
        os.fsync(stream.fileno())

        super_block = read_super(stream)
        check = read_file(stream, super_block,
                          resolve(stream, super_block, target))
    if check != payload:
        raise ValueError("verificacao falhou: o ficheiro lido difere")
    print("adicionado: {} (inode novo, {} bytes, modo {:o})".format(
        target, len(payload), mode))
    print("escrito: {}".format(output))
    return 0


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    mode = sys.argv[1]
    if mode == "--info":
        target = sys.argv[3] if len(sys.argv) > 3 else "usr/bin/girotron"
        return info(sys.argv[2], target)
    if mode == "--replace":
        if len(sys.argv) != 6:
            print(__doc__)
            return 2
        return replace(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
    if mode == "--dump" and len(sys.argv) == 5:
        return dump(sys.argv[2], sys.argv[3], sys.argv[4])
    if mode == "--rename" and len(sys.argv) == 6:
        return rename_entry(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
    if mode == "--add" and len(sys.argv) >= 6:
        extra = sys.argv[6] if len(sys.argv) > 6 else "755"
        return add(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5],
                   mode=int(extra, 8))
    print(__doc__)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())