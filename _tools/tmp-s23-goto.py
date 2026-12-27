#!/usr/bin/env python3
"""Leva o ponteiro do convidado a (x, y) iterando com medicao (S23/S24).

O ganho do rato no MINIX varia de evento para evento (0,2x a 2,5x), por isso
cada passo e': captura -> movimento em passos de 8 px -> captura -> diferenca.
A ponta do ponteiro esta' no canto do glifo que "cresce" no sentido do
movimento (a seta aponta para cima/esquerda).

Uso: python3 tmp-s23-goto.py <porta> <x> <y> [tentativas]
"""
import json
import socket
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
GW = 10
GH = 12
CLOCK_BOX = (0, 200, 0, 30)   # x0, x1, y0, y1 -- o relogio muda sem ser o rato


def qmp(port):
    sock = socket.create_connection(("127.0.0.1", port), 20)
    stream = sock.makefile("rwb", buffering=0)

    def readline():
        line = stream.readline()
        if not line:
            raise SystemExit("QMP fechou")
        return json.loads(line.decode("utf-8", "replace"))

    readline()
    stream.write(b'{"execute":"qmp_capabilities"}\n')
    readline()

    def command(payload):
        stream.write((json.dumps(payload) + "\n").encode())
        while True:
            answer = readline()
            if "event" in answer:
                continue
            return answer

    return sock, command


def load_ppm(path):
    data = Path(path).read_bytes()
    i = 3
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


def changed(path_a, path_b):
    w1, h1, pa = load_ppm(path_a)
    w2, h2, pb = load_ppm(path_b)
    if (w1, h1) != (w2, h2):
        return set()
    mask = set()
    row_bytes = w1 * 3
    for y in range(h1):
        base = y * row_bytes
        if pa[base:base + row_bytes] == pb[base:base + row_bytes]:
            continue
        for x in range(w1):
            o = base + x * 3
            if pa[o:o + 3] != pb[o:o + 3]:
                if CLOCK_BOX[0] <= x <= CLOCK_BOX[1] and \
                        CLOCK_BOX[2] <= y <= CLOCK_BOX[3]:
                    continue
                mask.add((x, y))
    return mask


def biggest(mask):
    best = None
    best_count = 0
    seen = set()
    for start in mask:
        if start in seen:
            continue
        stack = [start]
        seen.add(start)
        xs = []
        ys = []
        while stack:
            x, y = stack.pop()
            xs.append(x)
            ys.append(y)
            for nx in (x - 1, x, x + 1):
                for ny in (y - 1, y, y + 1):
                    if (nx, ny) in mask and (nx, ny) not in seen:
                        seen.add((nx, ny))
                        stack.append((nx, ny))
        if len(xs) > best_count:
            best_count = len(xs)
            best = (min(xs), max(xs), min(ys), max(ys))
    return best, best_count


def step_move(command, dx, dy):
    """Movimento em passos de 8 (o caminho que o desktop acompanha)."""
    while dx or dy:
        sx = 8 if dx > 8 else (-8 if dx < -8 else dx)
        sy = 8 if dy > 8 else (-8 if dy < -8 else dy)
        dx -= sx
        dy -= sy
        events = []
        if sx:
            events.append({"type": "rel",
                           "data": {"axis": "x", "value": sx}})
        if sy:
            events.append({"type": "rel",
                           "data": {"axis": "y", "value": sy}})
        command({"execute": "input-send-event", "arguments": {"events": events}})
        time.sleep(0.03)


def main():
    port = int(sys.argv[1])
    target_x = int(sys.argv[2])
    target_y = int(sys.argv[3])
    attempts = int(sys.argv[4]) if len(sys.argv) > 4 else 14
    sock, command = qmp(port)
    a = "/tmp/s23-goto-a.ppm"
    b = "/tmp/s23-goto-b.ppm"
    pos = None
    for attempt in range(attempts):
        command({"execute": "screendump", "arguments": {"filename": a}})
        if pos is None:
            dx, dy = 24, -24
        else:
            dx = target_x - pos[0]
            dy = target_y - pos[1]
            if abs(dx) <= 5 and abs(dy) <= 5:
                print("chegou: %d,%d" % pos)
                sock.close()
                return 0
            dx = int(dx / 1.6)
            dy = int(dy / 1.6)
            if not dx and not dy:
                dx = 8
        step_move(command, dx, dy)
        time.sleep(2.0)
        command({"execute": "screendump", "arguments": {"filename": b}})
        mask = changed(a, b)
        if not mask:
            print("passo %d perdido" % attempt, flush=True)
            continue
        box, count = biggest(mask)
        if box is None or count < 12 or (box[1] - box[0]) < GW or \
                (box[3] - box[2]) < GH:
            print("passo %d sem glifo (count %d)" % (attempt, count or 0),
                flush=True)
            continue
        # Sentido do movimento: a ponta nova e' o canto de onde "sai" a caixa.
        if dx < 0:
            pos_x = box[0]
        else:
            pos_x = box[1] - GW + 1
        if dy < 0:
            pos_y = box[2]
        else:
            pos_y = box[3] - GH + 1
        pos = (pos_x, pos_y)
        print("passo %d: cursor em %d,%d (alvo %d,%d)" %
            (attempt, pos_x, pos_y, target_x, target_y), flush=True)
    sock.close()
    print("fim sem chegar")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())