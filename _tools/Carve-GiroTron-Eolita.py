#!/usr/bin/env python3
"""Carve the Eolita (`girotron`) binary out of an extracted RAM-root (root.mfs).

The image is the reference: the RAM-root keeps the exact userland that boots,
so carving the ELF out of it and disassembling its mount code is the only way
to compare the working Eolita with the source tree.

Usage:
    python3 _tools/Carve-GiroTron-Eolita.py <root.mfs> <output-dir>
"""

import hashlib
import struct
import sys
from pathlib import Path

MARKERS = (b"Falha ao listar (erro", b"eolite", b"Eolita", b"girotron-net")


def elf_total_size(data, offset):
    if data[offset:offset + 4] != b"\x7fELF":
        return 0
    if data[offset + 4] != 1 or data[offset + 5] != 1:
        return 0
    (phoff,) = struct.unpack_from("<I", data, offset + 28)
    (shoff,) = struct.unpack_from("<I", data, offset + 32)
    (phentsize,) = struct.unpack_from("<H", data, offset + 42)
    (phnum,) = struct.unpack_from("<H", data, offset + 44)
    (shentsize,) = struct.unpack_from("<H", data, offset + 46)
    (shnum,) = struct.unpack_from("<H", data, offset + 48)
    end = 0
    for index in range(phnum):
        base = offset + phoff + index * phentsize
        p_type, p_offset, _vaddr, _paddr, p_filesz = struct.unpack_from(
            "<IIIII", data, base)
        if p_type != 1:
            continue
        end = max(end, p_offset + p_filesz)
    if shoff and shnum:
        end = max(end, shoff + shnum * shentsize)
    return end


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    root = Path(sys.argv[1])
    output = Path(sys.argv[2])
    output.mkdir(parents=True, exist_ok=True)
    data = root.read_bytes()

    found = []
    position = 0
    while True:
        position = data.find(b"\x7fELF", position)
        if position < 0:
            break
        size = elf_total_size(data, position)
        start = position
        position += 1
        if size < 64 * 1024:
            continue
        blob = data[start:start + size]
        hits = [marker for marker in MARKERS if marker in blob]
        if not hits:
            continue
        name = "elf-{:08x}".format(start)
        digest = hashlib.sha256(blob).hexdigest()
        found.append((start, size, name, digest, hits))
        (output / name).write_bytes(blob)
        print("ELF at {} size {} sha256 {} markers {}".format(
            start, size, digest, ",".join(h.decode() for h in hits)))

    for start, size, name, digest, _hits in found:
        print("{} start={} size={} sha256={}".format(name, start, size, digest))
    print("total ELF blobs with GiroTron markers: {}".format(len(found)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
