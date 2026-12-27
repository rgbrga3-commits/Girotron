#!/usr/bin/env python3
"""Localiza o cursor do guest: captura, move com QMP, captura e compara.

Uso: python3 tmp-qmp-pointer.py <porta> <dx> <dy>
  dx/dy sao os valores QMP (o guest anda 2x e o eixo Y do QMP e' ao contrario
  do que se poderia supor -- ver os ensaios de 2026-12-19).
Imprime a caixa da diferenca (onde estava / ficou o cursor).
"""
import json
import socket
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent


def ppm(path):
    data = Path(path).read_bytes()
    i = 3  # "P6\n"
    fields = []
    while len(fields) < 3:
        while data[i:i + 1].isspace():
            i += 1
        start = i
        while not data[i:i + 1].isspace():
            i += 1
        fields.append(int(data[start:i]))
    i += 1
    w, h, _ = fields
    return w, h, data[i:i + w * h * 3]


def shot(port, name):
    subprocess.run(["python3", str(HERE / "tmp-qmp-shot.py"), name, str(port)],
                   check=True, capture_output=True)


def main():
    port = sys.argv[1]
    dx = sys.argv[2]
    dy = sys.argv[3]
    a = "/tmp/ptr-a.ppm"
    b = "/tmp/ptr-b.ppm"
    shot(port, a)
    subprocess.run(["python3", str(HERE / "tmp-qmp-mouse.py"), port, dx, dy,
                    "0"], check=True, capture_output=True)
    time.sleep(3.0)   # TCG: da' tempo ao convidado para ler o evento
    shot(port, b)
    w1, h1, pa = ppm(a)
    w2, h2, pb = ppm(b)
    xs = []
    ys = []
    if (w1, h1) != (w2, h2):
        print("tamanhos diferentes")
        return 1
    for y in range(40, h1):   # ignora a barra de topo (relogio muda)
        row = y * w1 * 3
        if pa[row:row + w1 * 3] != pb[row:row + w1 * 3]:
            ys.append(y)
            for x in range(w1):
                o = row + x * 3
                if pa[o:o + 3] != pb[o:o + 3]:
                    xs.append(x)
    if not xs:
        print("sem diferenca (o rato nao mexeu?)")
        return 0
    print("dif box: x %d..%d  y %d..%d" % (min(xs), max(xs), min(ys), max(ys)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
