#!/usr/bin/env python3
"""S57 (2026-12-25): lista os modulos do ISO cd9660 da imagem e diz a classe
de cada ELF (o KERNEL e os MODxx vivem no ISO; a RAM-root esta comprimida em
zlib dentro do MOD06_MEMORY, ver Patch-GiroTron-MemoryModule.py).

Uso: python scan64iso.py <imagem.img> [relatorio.txt]
"""
import struct
import sys
from pathlib import Path

ISO_BLOCK = 2048


def registos(dados):
    index = 0
    while index < len(dados):
        length = dados[index]
        if length == 0:
            index = ((index // ISO_BLOCK) + 1) * ISO_BLOCK
            continue
        record = dados[index:index + length]
        nome = record[33:33 + record[32]].split(b";")[0].decode(
            "latin-1", "replace")
        yield (nome, struct.unpack_from("<I", record, 2)[0],
               struct.unpack_from("<I", record, 10)[0], record[25])
        index += length


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    img = Path(sys.argv[1])
    rel = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    linhas = ["imagem: %s" % img]
    with open(img, "rb") as f:
        f.seek(16 * ISO_BLOCK)
        pvd = f.read(ISO_BLOCK)
        if pvd[0] != 1:
            raise SystemExit("PVD cd9660 nao encontrado no setor 16")
        lba = struct.unpack_from("<I", pvd, 156 + 2)[0]
        tam = struct.unpack_from("<I", pvd, 156 + 10)[0]
        f.seek(lba * ISO_BLOCK)
        raiz = f.read(tam)
        elf64 = 0
        elf32 = 0
        for nome, ext, size, flags in registos(raiz):
            if flags & 2:
                continue
            if nome in (".", ".."):
                continue
            f.seek(ext * ISO_BLOCK)
            dados = f.read(min(size, 64))
            linha = "  %-20s %9d B" % (nome, size)
            if dados[:4] == b"\x7fELF" and len(dados) >= 20:
                classe = dados[4]
                maquina = struct.unpack_from("<H", dados, 18)[0]
                linha += "  ELF classe=%d maquina=%d" % (classe, maquina)
                if classe == 1 and maquina == 3:
                    elf32 += 1
                elif classe == 2 or maquina == 62:
                    elf64 += 1
                    linha += " !! 64 BITS"
            linhas.append(linha)
            if nome.upper().startswith("MOD06"):
                # A RAM-root vai aqui dentro comprimida em zlib (4 B de tamanho
                # + fluxo); o conteudo dessa MFS e' verificado a parte pelo
                # scan64.py, depois de Patch-GiroTron-MemoryModule.py --extract.
                linhas.append("    MOD06: RAM-root comprimida (zlib) la dentro;"
                              " o conteudo e' o do scan64.py")
        linhas.append("")
        linhas.append("modulos ELF 32 bits i386: %d" % elf32)
        linhas.append("modulos ELF 64 bits     : %d" % elf64)
        linhas.append("VEREDICTO: %s" % (
            "OK: o ISO nao tem ELF 64 bits" if elf64 == 0
            else "ATENCAO: ha ELF 64 bits no ISO"))
    texto = "\n".join(linhas)
    print(texto)
    if rel is not None:
        rel.write_text(texto + "\n", encoding="utf-8")
    return 0 if elf64 == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
