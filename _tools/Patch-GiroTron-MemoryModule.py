#!/usr/bin/env python3
"""Le e substitui a RAM-root comprimida embutida no modulo MOD06_MEMORY.

O `mod06_memory` e o binario do servico `memory` com a RAM-root la dentro:
uma cabeca de 4 bytes little-endian com o tamanho descomprimido seguida do
fluxo zlib. Como o fluxo zlib termina com um marcador proprio, o espaco que
sobra depois dele pode ficar a zeros -- o que permite substituir a RAM-root
sem mexer no layout da ISO nem nas particoes da imagem.

Uso:

    python3 Patch-GiroTron-MemoryModule.py --info <imagem.img>
    python3 Patch-GiroTron-MemoryModule.py --extract <imagem.img> <root.mfs>
    python3 Patch-GiroTron-MemoryModule.py --replace <imagem.img> \\
        <novo-root.mfs> <imagem-de-saida.img>
"""
import struct
import sys
import zlib
from pathlib import Path

ISO_BLOCK = 2048
MODULE_NAME = b"MOD06_MEMORY"


def find_module(image, name=MODULE_NAME):
    """(extensao, tamanho) do registo cd9660 do modulo, em bytes."""
    with open(image, "rb") as handle:
        handle.seek(16 * ISO_BLOCK)
        pvd = handle.read(ISO_BLOCK)
        if pvd[0] != 1:
            raise ValueError("PVD cd9660 nao encontrado no setor 16")
        root_lba = struct.unpack_from("<I", pvd, 156 + 2)[0]
        root_size = struct.unpack_from("<I", pvd, 156 + 10)[0]
        handle.seek(root_lba * ISO_BLOCK)
        data = handle.read(root_size)
    index = 0
    while index < len(data):
        length = data[index]
        if length == 0:
            index = ((index // ISO_BLOCK) + 1) * ISO_BLOCK
            continue
        record = data[index:index + length]
        if record[32]:
            entry = record[33:33 + record[32]]
            if entry.split(b";")[0] == name.split(b";")[0]:
                return (struct.unpack_from("<I", record, 2)[0],
                        struct.unpack_from("<I", record, 10)[0])
        index += length
    raise ValueError("{} nao existe na imagem".format(name.decode()))


def read_module(image):
    extent, size = find_module(image)
    with open(image, "rb") as handle:
        handle.seek(extent * ISO_BLOCK)
        data = handle.read(size)
    if len(data) != size:
        raise ValueError("leitura curta do modulo")
    return extent, data


def elf_segments(data):
    """Segmentos PT_LOAD de um ELF de 32 bits."""
    if data[:4] != b"\x7fELF" or data[4] != 1:
        raise ValueError("o modulo nao e um ELF de 32 bits")
    phoff = struct.unpack_from("<I", data, 28)[0]
    phentsize, phnum = struct.unpack_from("<HH", data, 42)
    segments = []
    for index in range(phnum):
        base = phoff + index * phentsize
        kind, offset, _vaddr, _paddr, filesz, memsz = struct.unpack_from(
            "<IIIIII", data, base)
        if kind == 1:
            segments.append({"offset": offset, "filesz": filesz,
                             "memsz": memsz})
    return segments


def locate_blob(data, expected_size):
    """(inicio, comprimento_comprimido, fim_do_espaco) do fluxo da RAM-root."""
    header = struct.pack("<I", expected_size)
    start = data.find(header)
    while start >= 0:
        candidate = start + 4
        if candidate + 2 <= len(data):
            first, second = data[candidate], data[candidate + 1]
            if first == 0x78 and ((first << 8) | second) % 31 == 0:
                inflater = zlib.decompressobj()
                produced = 0
                consumed = 0
                step = 64 * 1024
                while not inflater.eof and consumed < len(data) - candidate:
                    chunk = data[candidate + consumed:
                                 candidate + consumed + step]
                    produced += len(inflater.decompress(chunk))
                    consumed += len(chunk)
                if inflater.eof and produced == expected_size:
                    end = len(data)
                    for segment in elf_segments(data):
                        stop = segment["offset"] + segment["filesz"]
                        if segment["offset"] <= start < stop:
                            end = min(end, stop)
                    return start, consumed - len(inflater.unused_data), end
        start = data.find(header, start + 1)
    raise ValueError("fluxo zlib da RAM-root nao encontrado no modulo")


def blob_payload(data, start, expected_size):
    header = struct.unpack_from("<I", data, start)[0]
    if header != expected_size:
        raise ValueError("cabeca da RAM-root inesperada: {}".format(header))
    inflater = zlib.decompressobj()
    output = bytearray()
    offset = start + 4
    while not inflater.eof:
        chunk = data[offset:offset + 1024 * 1024]
        if not chunk:
            raise ValueError("fluxo zlib truncado")
        output += inflater.decompress(chunk)
        offset += len(chunk)
    return bytes(output)


def find_blob_anywhere(data):
    """(inicio, tamanho_descomprimido) do blob, sem saber o tamanho a priori."""
    candidates = []
    for marker in (b"\x78\x01", b"\x78\x9c", b"\x78\xda", b"\x78\x5e"):
        start = data.find(marker)
        while start > 4:
            size = struct.unpack_from("<I", data, start - 4)[0]
            if 1024 < size <= 0xFFFFFFFF and size not in candidates:
                candidates.append(size)
            start = data.find(marker, start + 1)
    for size in candidates:
        try:
            start, _consumed, _end = locate_blob(data, size)
        except (ValueError, zlib.error):
            continue
        return start, size
    raise ValueError("RAM-root comprimida nao encontrada no modulo")


def inflate_to(data, start, sink, digest):
    """Descomprime o fluxo a partir de `start+4`, escrevendo em `sink`."""
    inflater = zlib.decompressobj()
    offset = start + 4
    total = 0
    while not inflater.eof:
        chunk = data[offset:offset + 1024 * 1024]
        if not chunk:
            raise ValueError("fluxo zlib truncado")
        produced = inflater.decompress(chunk)
        if sink is not None:
            sink.write(produced)
        if digest is not None:
            digest.update(produced)
        total += len(produced)
        offset += len(chunk)
    return total


def compress_file(path, level):
    header = struct.pack("<I", Path(path).stat().st_size)
    compressor = zlib.compressobj(level=level)
    parts = [header]
    with open(path, "rb") as handle:
        while True:
            chunk = handle.read(1024 * 1024)
            if not chunk:
                break
            parts.append(compressor.compress(chunk))
    parts.append(compressor.flush())
    return b"".join(parts)


def info(image):
    extent, data = read_module(image)
    start, size = find_blob_anywhere(data)
    _start, consumed, end = locate_blob(data, size)
    print("MOD06_MEMORY: extensao {} tamanho {} bytes".format(extent, len(data)))
    print("  RAM-root   : cabeca+fluxo em +{} ({} bytes comprimidos)".format(
        start, consumed))
    print("  descomprim.: {} bytes".format(size))
    print("  espaco     : {} bytes ate ao fim do segmento".format(end - start))
    print("  folga      : {} bytes".format(end - start - 4 - consumed))
    for index, segment in enumerate(elf_segments(data)):
        print("  segmento {}: offset {} filesz {} memsz {}".format(
            index, segment["offset"], segment["filesz"], segment["memsz"]))
    return 0


def extract(image, output):
    _extent, data = read_module(image)
    start, size = find_blob_anywhere(data)
    with open(output, "wb") as handle:
        total = inflate_to(data, start, handle, None)
    if total != size:
        raise ValueError("tamanho descomprimido {} != cabeca {}".format(
            total, size))
    print("extraido: {} ({} bytes)".format(output, total))
    return 0


def replace(image, new_mfs, output):
    import hashlib
    import shutil

    extent, data = read_module(image)
    start, old_size = find_blob_anywhere(data)
    _start, consumed, end = locate_blob(data, old_size)
    available = end - start - 4
    print("RAM-root atual: {} bytes descomprimidos, {} comprimidos, "
          "espaco {} bytes".format(old_size, consumed, available))
    new_size = Path(new_mfs).stat().st_size
    payload = None
    for level in (9, 6, 1):
        blob = compress_file(new_mfs, level)
        print("  nivel {}: cabeca+fluxo = {} bytes ({})".format(
            level, len(blob),
            "cabe" if len(blob) - 4 <= available else "NAO cabe"))
        if len(blob) - 4 <= available:
            payload = blob
            break
    if payload is None:
        raise ValueError(
            "a RAM-root comprimida nao cabe em {} bytes; era preciso mudar o "
            "layout da imagem".format(available))
    shutil.copyfile(image, output)
    with open(output, "r+b") as handle:
        # Preencher apenas ate ao fim do blob ANTIGO: o que vem depois no
        # segmento sao dados do driver (o `imgrd_size` vem de simbolos) e nao
        # pode ser apagado.
        old_total = 4 + consumed
        block = bytearray(payload)
        if len(block) < old_total:
            block += b"\0" * (old_total - len(block))
        handle.seek(extent * ISO_BLOCK + start)
        handle.write(bytes(block))
        handle.flush()
    # Verificacao: reler o modulo da imagem de saida e comparar o fluxo.
    _extent2, check_data = read_module(output)
    check_start, check_size = find_blob_anywhere(check_data)
    digest = hashlib.sha256()
    total = inflate_to(check_data, check_start, None, digest)
    expect = hashlib.sha256()
    with open(new_mfs, "rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            expect.update(chunk)
    if total != new_size or digest.hexdigest() != expect.hexdigest():
        raise ValueError("verificacao falhou: a RAM-root relida difere")
    print("verificado: {} bytes descomprimidos iguais (sha256 {})".format(
        total, digest.hexdigest()[:16]))
    print("escrito: {}".format(output))
    return 0


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    mode = sys.argv[1]
    if mode == "--info" and len(sys.argv) == 3:
        return info(sys.argv[2])
    if mode == "--extract" and len(sys.argv) == 4:
        return extract(sys.argv[2], sys.argv[3])
    if mode == "--replace" and len(sys.argv) == 5:
        return replace(sys.argv[2], sys.argv[3], sys.argv[4])
    print(__doc__)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())