#!/usr/bin/env python3
"""Descompactador do formato kpack do KolibriOS (KPCK).

Formato (confirmado pela fonte do kpack: programs * kpack_header.h):

    offset 0   : 4 bytes  "KPCK"
    offset 4   : 4 bytes  tamanho descompactado (little-endian)
    offset 8   : 4 bytes  flags (little-endian, so o 1.o byte interessa)
    offset 12  : fluxo LZMA1 cru (sem cabecalho LZMA-alone)

  flags[0] = 0x01 -> sem filtro BCJ
  flags[0] = 0x41 -> filtro BCJ x86  (kpack_bcj1)
  flags[0] = 0x81 -> filtro BCJ2     (kpack_bcj2, nao suportado aqui)

Utilizacao:
    python3 kpack_unpack.py Eolite.kex eolite.bin
"""

import lzma
import sys


FLAGS_BCJ_NONE = 0x01
FLAGS_BCJ1 = 0x41
FLAGS_BCJ2 = 0x81

# Combinacoes de propriedades LZMA1 tentadas, por ordem de probabilidade.
# O kpack usa o codificador padrao (lc=3, lp=0, pb=2), mas tentamos variantes.
PROPRIEDADES = (
    (3, 0, 2),
    (0, 0, 2),
    (4, 0, 2),
    (3, 0, 0),
    (0, 0, 0),
    (2, 0, 2),
    (1, 0, 2),
)

DICT_SIZES = (1 << 23, 1 << 24, 1 << 22, 1 << 25)


def ler_cabecalho(dados):
    if dados[0:4] != b"KPCK":
        raise SystemExit("erro: nao e um ficheiro kpack (falta o magic KPCK)")
    descompactado = int.from_bytes(dados[4:8], "little")
    flags = int.from_bytes(dados[8:12], "little")
    return descompactado, flags


def descompactar(dados, descompactado, flags, verbose=True):
    fluxo = dados[12:]
    filtros_bcj = []
    if flags & 0xFF == FLAGS_BCJ1:
        filtros_bcj = [{"id": lzma.FILTER_X86}]
    elif flags & 0xFF == FLAGS_BCJ2:
        raise SystemExit("erro: flags BCJ2 (0x81) ainda nao suportadas")

    ultimo_erro = None
    for lc, lp, pb in PROPRIEDADES:
        for dict_size in DICT_SIZES:
            filtros = list(filtros_bcj) + [{
                "id": lzma.FILTER_LZMA1,
                "dict_size": dict_size,
                "lc": lc,
                "lp": lp,
                "pb": pb,
            }]
            try:
                saida = lzma.decompress(
                    fluxo, format=lzma.FORMAT_RAW, filters=filtros)
            except (lzma.LZMAError, EOFError) as erro:
                ultimo_erro = erro
                continue
            if len(saida) != descompactado:
                ultimo_erro = "tamanho %d != esperado %d" % (
                    len(saida), descompactado)
                continue
            if verbose:
                print("  ok: lc=%d lp=%d pb=%d dict=%d (BCJ=%s)" % (
                    lc, lp, pb, dict_size, "x86" if filtros_bcj else "nao"))
            return saida
    raise SystemExit("erro: nao foi possivel descompactar (%s)\n"
                     "  Nota: o kpack classico (v0.39 e anteriores, o do\n"
                     "  Eolite de 2008) nao usa LZMA: tem algoritmo proprio\n"
                     "  (LZ77/Huffman) e precisa do descompactador original\n"
                     "  kpack.asm. Este script so cobre o kpack moderno\n"
                     "  (oficialmente descrito como liblzma + BCJ)."
                     % (ultimo_erro,))


def main(argv):
    if len(argv) < 2:
        raise SystemExit(__doc__)
    with open(argv[1], "rb") as ficheiro:
        dados = ficheiro.read()
    descompactado, flags = ler_cabecalho(dados)
    print("%s: descompactado=%d bytes, flags=0x%02X, empacotado=%d bytes" % (
        argv[1], descompactado, flags & 0xFF, len(dados)))
    saida = descompactar(dados, descompactado, flags)
    if saida[0:8] == b"MENUET01":
        print("  assinatura: MENUET01 (executavel KolibriOS)")
    else:
        print("  assinatura: %r" % (saida[0:8],))
    if len(argv) > 2:
        with open(argv[2], "wb") as ficheiro:
            ficheiro.write(saida)
        print("  escrito: %s" % argv[2])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
