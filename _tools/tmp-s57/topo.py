#!/usr/bin/env python3
"""S57: le a cor da tinta das letras USB e NET na barra de topo do PPM.

Uso: python topo.py <shot.ppm> [<shot.ppm> ...]
Para cada shot imprime a cor dominante em cada caixa (x 796..814 = USB,
x 828..846 = NET, para ecra 1024x768; a formula geral esta em
eternity_button_box: icon_x = W - strlen("VBE WxH")*6 - 14 - 24 - 10).
"""
import sys
from pathlib import Path

CINZA = (148, 163, 184)
AMARELO = (250, 204, 21)
VERDE = (74, 222, 128)
VERMELHO = (248, 113, 113)
NOMES = {(148, 163, 184): "cinza", (250, 204, 21): "amarelo",
         (74, 222, 128): "verde", (248, 113, 113): "vermelho"}


def read_ppm(path):
    data = Path(path).read_bytes()
    if not data.startswith(b"P6"):
        raise SystemExit("nao e' PPM P6: %s" % path)
    pos = 2
    vals = []
    while len(vals) < 3:
        while data[pos:pos + 1].isspace():
            pos += 1
        start = pos
        while not data[pos:pos + 1].isspace():
            pos += 1
        vals.append(int(data[start:pos]))
    pos += 1
    w, h, _ = vals
    return w, h, data[pos:pos + w * h * 3]


def cor(w, pix, x0, x1, y0, y1):
    conta = {}
    for y in range(y0, y1):
        base = (y * w + x0) * 3
        for x in range(x0, x1):
            p = (pix[base], pix[base + 1], pix[base + 2])
            base += 3
            if p in NOMES:
                conta[NOMES[p]] = conta.get(NOMES[p], 0) + 1
    if not conta:
        return "-"
    melhor = max(conta, key=lambda k: conta[k])
    return "%s(%d)" % (melhor, conta[melhor])


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    for arg in sys.argv[1:]:
        w, h, pix = read_ppm(arg)
        modo = "VBE %dx%d" % (w, h)
        icon_x = w - len(modo) * 6 - 14 - 24 - 10
        usb = (icon_x - 108, icon_x - 90)
        net = (icon_x - 76, icon_x - 58)
        print("%-28s USB=%-12s NET=%-12s" %
              (Path(arg).name, cor(w, pix, usb[0], usb[1], 8, 21),
               cor(w, pix, net[0], net[1], 8, 21)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
