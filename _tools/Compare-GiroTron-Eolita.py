#!/usr/bin/env python3
"""Compara os segmentos de codigo do binario da uiL com o do build atual.

Prova se o fonte do projeto gera o mesmo codigo que a imagem de referencia:
o Eolita e estatico, por isso os segmentos PT_LOAD tem de coincidir byte a
byte, exceto as diferencas de metadados de strip.

Uso:
    python3 _tools/Compare-GiroTron-Eolita.py <bin-imagem> <bin-build> <saida.txt>
"""

import hashlib
import struct
import sys
from pathlib import Path


def load_segments(data):
    (phoff,) = struct.unpack_from("<I", data, 28)
    (phentsize,) = struct.unpack_from("<H", data, 42)
    (phnum,) = struct.unpack_from("<H", data, 44)
    segments = []
    for index in range(phnum):
        base = phoff + index * phentsize
        (p_type, p_offset, p_vaddr, _paddr, p_filesz, p_memsz, p_flags,
         _align) = struct.unpack_from("<IIIIIIII", data, base)
        segments.append((p_type, p_offset, p_vaddr, p_filesz, p_memsz,
                         p_flags))
    return segments


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    image = Path(sys.argv[1]).read_bytes()
    build = Path(sys.argv[2]).read_bytes()
    report = []

    report.append("imagem: {} bytes".format(len(image)))
    report.append("build : {} bytes".format(len(build)))

    image_segments = load_segments(image)
    build_segments = load_segments(build)
    report.append("segmentos imagem={} build={}".format(
        len(image_segments), len(build_segments)))

    identical = True
    count = min(len(image_segments), len(build_segments))
    for index in range(count):
        i_type, i_off, i_vaddr, i_filesz, i_memsz, i_flags = \
            image_segments[index]
        b_type, b_off, b_vaddr, b_filesz, b_memsz, b_flags = \
            build_segments[index]
        if i_type != 1:
            continue
        i_blob = image[i_off:i_off + i_filesz]
        b_blob = build[b_off:b_off + b_filesz]
        same = i_blob == b_blob
        identical = identical and same
        report.append(
            "PT_LOAD[{idx}] vaddr=0x{vaddr:08x} filesz={fsz} "
            "sha_imagem={sha1} sha_build={sha2} igual={same}".format(
                idx=index, vaddr=i_vaddr, fsz=i_filesz,
                sha1=hashlib.sha256(i_blob).hexdigest(),
                sha2=hashlib.sha256(b_blob).hexdigest(),
                same=same))
        if not same:
            first = next((n for n in range(min(len(i_blob), len(b_blob)))
                          if i_blob[n] != b_blob[n]),
                         min(len(i_blob), len(b_blob)))
            report.append("  primeiro byte diferente: offset {}".format(first))

    report.append("SEGMENTOS_DE_CODIGO_IGUAIS = {}".format(identical))
    Path(sys.argv[3]).write_text("\n".join(report) + "\n", encoding="utf-8")
    print("\n".join(report))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
