#!/usr/bin/env python3
"""Analise rapida de capturas PPM do runner: fraccao de pixels nao-pretos e cores."""
import sys
from pathlib import Path


def analyze(path):
    data = Path(path).read_bytes()
    if not data.startswith(b"P6"):
        return "{}: nao e P6".format(path)
    # cabecalho: P6<ws>w<ws>h<ws>max<ws>
    idx = 2
    tokens = []

    def skip_ws(i):
        while i < len(data) and data[i] in b" \t\r\n\v\f":
            i += 1
        return i

    idx = skip_ws(idx)
    while len(tokens) < 3:
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n\v\f":
            idx += 1
        tokens.append(data[start:idx])
        idx = skip_ws(idx)
    width, height, maxv = (int(t) for t in tokens)
    pixels = data[idx:]
    total = width * height
    nonblack = 0
    colors = {}
    step = max(1, total // 200000)
    sampled = 0
    for p in range(0, total, step):
        o = p * 3
        if o + 2 >= len(pixels):
            break
        r, g, b = pixels[o], pixels[o + 1], pixels[o + 2]
        sampled += 1
        if (r, g, b) != (0, 0, 0):
            nonblack += 1
        key = (r >> 5, g >> 5, b >> 5)
        colors[key] = colors.get(key, 0) + 1
    top = sorted(colors.items(), key=lambda kv: -kv[1])[:6]
    return ("{}: {}x{} nao-pretos={}/{} ({:.1f}%) cores_top={}".format(
        Path(path).name, width, height, nonblack, sampled,
        100.0 * nonblack / max(1, sampled),
        [("RGB{}-{}".format(k, v)) for k, v in top]))


if __name__ == "__main__":
    for arg in sys.argv[1:]:
        try:
            print(analyze(arg))
        except Exception as exc:  # noqa: BLE001
            print("{}: erro {}".format(arg, exc))
