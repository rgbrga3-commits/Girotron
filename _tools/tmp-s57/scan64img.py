#!/usr/bin/env python3
"""S57 (2026-12-25): procura ELF de 64 bits DENTRO da imagem crua (nao so' na
RAM-root): o KERNEL e os modulos de arranque vivem fora da MFS e o scan64.py
so' le a RAM-root.

Uso: python scan64img.py <ficheiro.img> [relatorio.txt]
"""
import struct
import sys
from pathlib import Path

CHUNK = 8 * 1024 * 1024


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    img = Path(sys.argv[1])
    rel = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    tamanho = img.stat().st_size
    achados = []
    outros = []
    elf = {"32": 0, "64": 0, "outro": 0}
    with open(img, "rb") as f:
        base = 0
        resto = b""
        while base < tamanho:
            bloco = f.read(CHUNK)
            if not bloco:
                break
            dados = resto + bloco
            pos = 0
            while True:
                i = dados.find(b"\x7fELF", pos)
                if i < 0 or i + 20 > len(dados):
                    break
                classe = dados[i + 4]
                maquina = struct.unpack_from("<H", dados, i + 18)[0]
                off = base - len(resto) + i
                if classe == 1 and maquina == 3:
                    elf["32"] += 1
                elif classe == 2 or maquina == 62:
                    elf["64"] += 1
                    achados.append((off, classe, maquina))
                else:
                    elf["outro"] += 1
                    outros.append((off, classe, maquina))
                pos = i + 4
            base += len(bloco)
            resto = dados[-19:]
    linhas = ["imagem: %s (%d bytes)" % (img, tamanho),
              "ELF 32 bits i386 : %d" % elf["32"],
              "ELF 64 bits      : %d" % elf["64"],
              "ELF de outro tipo: %d" % elf["outro"]]
    for off, classe, maquina in achados:
        linhas.append("  !! ELF64 em 0x%08x (setor %d) classe=%d maquina=%d" %
                      (off, off // 512, classe, maquina))
    for off, classe, maquina in outros:
        linhas.append("  ?? ELF de outro tipo em 0x%08x (setor %d) "
                      "classe=%d maquina=%d" % (off, off // 512, classe,
                                                maquina))
    linhas.append("VEREDICTO: %s" % (
        "OK: nenhum ELF 64 bits na imagem" if elf["64"] == 0
        else "ATENCAO: ha ELF 64 bits na imagem"))
    texto = "\n".join(linhas)
    print(texto)
    if rel is not None:
        rel.write_text(texto + "\n", encoding="utf-8")
    return 0 if elf["64"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
