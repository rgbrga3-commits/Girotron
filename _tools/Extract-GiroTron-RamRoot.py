"""Extrai a RAM-root (root.mfs) de uma imagem GiroTron 15b.

O modulo `mod06_memory` e um ELF cujo segundo segmento LOAD traz a RAM-root
comprimida: 4 bytes de tamanho (little endian) seguidos de um fluxo zlib
(tratado pelo servico `memory` com uncompress()). Este utilitario descomprime
esse segmento para um ficheiro, o que permite verificar *exatamente* o userland
que a imagem leva (rc, servicos, configs), coisa que uma pesquisa de texto nos
bytes crus da imagem nao permite.

Uso:
    python3 _tools/Extract-GiroTron-RamRoot.py <imagem.img> <root.mfs>
"""

import struct
import sys
import zlib
from pathlib import Path

import replace_girotron_ramroot as rr


def load_module(path):
    with path.open("rb") as stream:
        volume = rr.read_volume(stream)
        module = rr.locate_module(stream, volume)
        stream.seek(module["extent"] * rr.BLOCK_SIZE)
        return stream.read(module["size"])


def elf_segments(data):
    (phoff,) = struct.unpack_from("<I", data, 28)
    (phentsize,) = struct.unpack_from("<H", data, 42)
    (phnum,) = struct.unpack_from("<H", data, 44)
    segments = []
    for index in range(phnum):
        base = phoff + index * phentsize
        p_type, p_offset, _vaddr, _paddr, p_filesz, p_memsz, p_flags = \
            struct.unpack_from("<IIIIIII", data, base)
        segments.append((p_type, p_offset, p_filesz, p_memsz, p_flags))
    return segments


def compressible_offsets(payload):
    """Devolve offsets onde pode comecar o fluxo zlib do imgrd.

    O servico memory le 4 bytes de tamanho (little endian) seguidos do fluxo
    zlib. O simbolo `imgrd` esta dentro do segmento LOAD, por isso procura-se
    primeiro pelos cabecalhos zlib habituais com um tamanho plausivel a frente.
    """
    candidates = []
    for magic in (b"\x78\x01", b"\x78\x9c", b"\x78\xda", b"\x78\x5e"):
        start = 0
        while True:
            index = payload.find(magic, start)
            if index < 0:
                break
            start = index + 1
            if index < 4:
                continue
            declared = int.from_bytes(payload[index - 4:index], "little")
            if 1 << 20 <= declared <= len(payload) * 4:
                candidates.append((index, declared))
    return candidates


def main():
    if len(sys.argv) != 3:
        print("usage: python3 _tools/Extract-GiroTron-RamRoot.py <image> <root.mfs>")
        return 2
    image = Path(sys.argv[1])
    output = Path(sys.argv[2])
    data = load_module(image)

    load_segments = [s for s in elf_segments(data) if s[0] == 1]
    if not load_segments:
        print("no LOAD segments in the memory module")
        return 1
    _type, p_offset, p_filesz, p_memsz, p_flags = max(
        load_segments, key=lambda segment: segment[2])
    payload = data[p_offset:p_offset + p_filesz]
    print("module size      : {} bytes".format(len(data)))
    print("image segment    : offset={} filesz={} memsz={} flags={:#x}".format(
        p_offset, p_filesz, p_memsz, p_flags))

    candidates = compressible_offsets(payload)
    if not candidates:
        print("no zlib stream with a plausible size header was found")
        return 1

    for offset, declared in candidates:
        try:
            decompressor = zlib.decompressobj()
            root = decompressor.decompress(payload[offset:], declared)
        except zlib.error:
            continue
        if len(root) != declared:
            print("candidate at {} -> {} bytes (header said {}), skipped".format(
                offset, len(root), declared))
            continue
        output.write_bytes(root)
        print("zlib stream at   : segment offset {} (file {})".format(
            offset, p_offset + offset))
        print("declared ramroot : {} bytes".format(declared))
        print("wrote            : {} ({} bytes)".format(output, len(root)))
        return 0

    print("zlib streams found but none decompressed to its declared size")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
