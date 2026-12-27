#!/usr/bin/env python3
"""S23: rato/cliques no convidado por QMP, com medicao do cursor.

O rato do QEMU (usb-mouse, eventos relativos) chega ao desktop do MINIX com
ganho variavel -- um unico evento `rel` de N pode andar N, 2N ou quase nada.
Por isso cada movimento e' MEDIDO: tira-se uma captura, manda-se um evento de
+16 px, tira-se outra e a caixa da diferenca diz onde o cursor estava e quanto
andou (o ponteiro e' um glifo de GW x GH pixeis com a ponta no canto superior
esquerdo).

Uso:
    python3 tmp-s23-drive.py shot <porta> <nome.ppm>
    python3 tmp-s23-drive.py click <porta> [left|right]
    python3 tmp-s23-drive.py pos <porta>
    python3 tmp-s23-drive.py goto <porta> <x> <y>
    python3 tmp-s23-drive.py move <porta> <dx> <dy>
"""
import json
import socket
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
GW = 12      # largura do glifo do ponteiro (pixeis)
GH = 12      # altura do glifo do ponteiro
TOP_SKIP = 40


def qmp(port):
    sock = socket.create_connection(("127.0.0.1", port), 15)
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


def shot(port, path, command=None):
    if command is None:
        sock, command = qmp(port)
    else:
        sock = None
    command({"execute": "screendump", "arguments": {"filename": str(path)}})
    if sock is not None:
        sock.close()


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


def diff_box(path_a, path_b, top_skip=None):
    if top_skip is None:
        top_skip = TOP_SKIP
    w1, h1, pa = load_ppm(path_a)
    w2, h2, pb = load_ppm(path_b)
    if (w1, h1) != (w2, h2):
        return None
    xs = []
    ys = []
    row_bytes = w1 * 3
    for y in range(top_skip, h1):
        base = y * row_bytes
        if pa[base:base + row_bytes] == pb[base:base + row_bytes]:
            continue
        for x in range(w1):
            o = base + x * 3
            if pa[o:o + 3] != pb[o:o + 3]:
                xs.append(x)
                ys.append(y)
    if not xs:
        return None
    return min(xs), max(xs), min(ys), max(ys)


def rel(command, dx, dy):
    events = []
    if dx:
        events.append({"type": "rel", "data": {"axis": "x", "value": int(dx)}})
    if dy:
        events.append({"type": "rel", "data": {"axis": "y", "value": int(dy)}})
    if events:
        command({"execute": "input-send-event", "arguments": {"events": events}})


def button(command, name, down):
    command({"execute": "input-send-event", "arguments": {"events": [
        {"type": "btn", "data": {"down": down, "button": name}}]}})


def changed_mask(path_a, path_b):
    w1, h1, pa = load_ppm(path_a)
    w2, h2, pb = load_ppm(path_b)
    if (w1, h1) != (w2, h2):
        return None
    mask = set()
    row_bytes = w1 * 3
    for y in range(h1):
        base = y * row_bytes
        if pa[base:base + row_bytes] == pb[base:base + row_bytes]:
            continue
        for x in range(w1):
            o = base + x * 3
            if pa[o:o + 3] != pb[o:o + 3]:
                mask.add((x, y))
    return mask


def largest_component_box(mask):
    """Caixa do maior grupo de pixeis ligados (o ponteiro; o relogio muda aos
    pedacos e cai em grupos pequenos)."""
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


def locate(port):
    """Localiza o ponteiro: captura, +8 px em x e y, captura e mede o glifo.

    Devolve a posicao DEPOIS do movimento (ponta do glifo) ou None. Repete se o
    evento se perder (o endpoint de interrupcao do rato no OHCI fica parado com
    frequencia e o primeiro evento a seguir cai). A ligacao QMP fica aberta do
    principio ao fim: o QEMU so' atende um cliente.
    """
    a = "/tmp/s23-loc-a.ppm"
    b = "/tmp/s23-loc-b.ppm"
    sock, command = qmp(port)
    try:
        for _ in range(6):
            shot(port, a, command)
            rel(command, 8, 8)
            time.sleep(2.5)
            shot(port, b, command)
            mask = changed_mask(a, b)
            if not mask:
                continue
            box, count = largest_component_box(mask)
            if box is None or count < 12:
                continue
            if (box[1] - box[0]) < GW or (box[3] - box[2]) < GH:
                continue
            return (box[1] - GW + 1, box[3] - GH + 1)
    finally:
        sock.close()
        time.sleep(0.5)
    return None


def goto_measured(port, target_x, target_y):
    """Vai para (x, y) medindo a posicao a cada passo (ganho do rato varia)."""
    for _ in range(10):
        pos = locate(port)
        if pos is None:
            print("ponteiro nao localizado")
            return 1
        print("cursor em %d,%d (alvo %d,%d)" %
            (pos[0], pos[1], target_x, target_y), flush=True)
        dx = target_x - pos[0]
        dy = target_y - pos[1]
        if abs(dx) <= 4 and abs(dy) <= 4:
            return 0
        sock, command = qmp(port)
        rel(command, int(dx / 2), int(dy / 2))
        sock.close()
        time.sleep(2.5)
    return 0


def measure(port):
    """Mede a posicao do ponteiro (ponta do glifo) e o ganho de +16 px."""
    sock, command = qmp(port)
    a = "/tmp/s23-a.ppm"
    b = "/tmp/s23-b.ppm"
    c = "/tmp/s23-c.ppm"
    shot(port, a, command)
    rel(command, 16, 0)
    time.sleep(1.2)
    shot(port, b, command)
    box = diff_box(a, b)
    if box is None:
        sock.close()
        return None
    mx = (box[1] - box[0] + 1) - GW
    pos_x = box[0] + mx
    pos_y = box[2]
    rel(command, 0, 16)
    time.sleep(1.2)
    shot(port, c, command)
    box2 = diff_box(b, c)
    if box2 is None:
        sock.close()
        return None
    my = (box2[3] - box2[2] + 1) - GH
    pos_y = box2[2] + my
    sock.close()
    gain_x = mx / 16.0 if mx else 1.0
    gain_y = my / 16.0 if my else 1.0
    return pos_x, pos_y, gain_x, gain_y


def goto(port, target_x, target_y):
    for _ in range(6):
        result = measure(port)
        if result is None:
            print("cursor nao encontrado")
            return 1
        pos_x, pos_y, gain_x, gain_y = result
        print("pos=%d,%d ganho=%.2f,%.2f" % (pos_x, pos_y, gain_x, gain_y),
            flush=True)
        dx = target_x - pos_x
        dy = target_y - pos_y
        if abs(dx) <= 3 and abs(dy) <= 3:
            return 0
        sock, command = qmp(port)
        rel(command, round(dx / gain_x), round(dy / gain_y))
        sock.close()
        time.sleep(1.2)
    return 0


def main():
    action = sys.argv[1]
    port = int(sys.argv[2])
    if action == "shot":
        shot(port, sys.argv[3])
        print("shot", sys.argv[3])
    elif action == "click":
        name = sys.argv[3] if len(sys.argv) > 3 else "left"
        sock, command = qmp(port)
        button(command, name, True)
        time.sleep(0.08)
        button(command, name, False)
        sock.close()
        print("click", name)
    elif action == "pos":
        result = measure(port)
        print("posicao:", result)
    elif action == "goto":
        return goto(port, int(sys.argv[3]), int(sys.argv[4]))
    elif action == "goto2":
        return goto_measured(port, int(sys.argv[3]), int(sys.argv[4]))
    elif action == "locate":
        print("cursor em", locate(port))
    elif action == "move":
        sock, command = qmp(port)
        rel(command, int(sys.argv[3]), int(sys.argv[4]))
        sock.close()
        print("move", sys.argv[3], sys.argv[4])
    else:
        print("acao desconhecida")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
