#!/usr/bin/env python3
"""Mostra o formato de um WAV (canais, taxa, bits, duracao, tamanho)."""

import sys
import wave


def main(argv):
    for path in argv[1:]:
        with wave.open(path, "rb") as handle:
            frames = handle.getnframes()
            rate = handle.getframerate()
            print("{}: {} canais, {} Hz, {}-bit, {:.2f} s, {} frames, {} bytes"
                .format(path, handle.getnchannels(), rate,
                    handle.getsampwidth() * 8,
                    frames / rate if rate else 0, frames,
                    frames * handle.getnchannels() * handle.getsampwidth()))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))