#!/usr/bin/env python3
"""Mostra onde dois binarios ELF estaticos diferem, ignorando cabecalhos.

Uso:
    python3 _tools/Show-GiroTron-Eolita-Diff.py <a> <b> <saida.txt> <n_bytes>
"""

import struct
import sys
from pathlib import Path


def segments(data):
    (phoff,) = struct.unpack_from("<I", data, 28)
    (phentsize,) = struct.unpack_from("<H", data, 42)
    (phnum,) = struct.unpack_from("<H", data, 44)
    result = []
    for index in range(phnum):
        base = phoff + index * phentsize
        (p_type, p_offset, p_vaddr, _paddr, p_filesz, _memsz, _flags,
         _align) = struct.unpack_from("<IIIIIIII", data, base)
        result.append((p_type, p_offset, p_vaddr, p_filesz))
    headers_end = phoff + phnum * phentsize
    return result, headers_end


def printable(blob):
    return "".join(chr(b) if 32 <= b < 127 else "." for b in blob)


def main():
    if len(sys.argv) != 5:
        print(__doc__)
        return 2
    first = Path(sys.argv[1]).read_bytes()
    second = Path(sys.argv[2]).read_bytes()
    lines = []
    first_segments, headers_end = segments(first)
    second_segments, _ = segments(second)

    for index, (i_type, i_off, i_vaddr, i_filesz) in enumerate(first_segments):
        if i_type != 1:
            continue
        b_off, b_filesz = second_segments[index][1], second_segments[index][3]
        start = max(headers_end, i_off)
        i_blob = first[start:i_off + i_filesz]
        b_blob = second[start:b_off + b_filesz]
        length = min(len(i_blob), len(b_blob))
        differences = [n for n in range(length)
                       if i_blob[n] != b_blob[n]]
        lines.append(
            "PT_LOAD[{idx}] vaddr=0x{vaddr:08x} comparados={n} "
            "bytes_diferentes={d}".format(
                idx=index, vaddr=i_vaddr, n=length, d=len(differences)))
        shown = 0
        for position in differences:
            if shown >= 12:
                lines.append("  ...")
                break
            window_start = max(0, position - 8)
            left = i_blob[window_start:window_start + 48]
            right = b_blob[window_start:window_start + 48]
            lines.append("  offset {}: imagem [{}]".format(
                position, printable(left)))
            lines.append("  offset {}: build  [{}]".format(
                position, printable(right)))
            shown += 1

    Path(sys.argv[3]).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
