#!/usr/bin/env python3
"""Teste interactivo do GiroTron no QEMU (monitor por socket).

Ao contrario dos testes em lote (que so mandam teclas), este fala com o monitor
do QEMU por um socket de dominio Unix, o que permite ver o ecra, decidir onde
esta cada botao e **clicar com o rato** -- e a unica forma de provar que os
botoes das janelas (fechar/minimizar/maximizar) respondem.

Sequencia:
  1. arranca o QEMU (perfil HP EliteDesk 705 G1 + Intel HDA) com o monitor num
     socket e o serial num ficheiro;
  2. espera pelo desktop (marcador no serial);
  3. acha os tres botoes pelo cor (vermelho/amarelo/verde da barra de titulo);
  4. clica: maximizar, restaurar, fechar -- e confirma pelas capturas;
  5. abre o Player (ALT+P), mede a barra de volume, clica no "+" e confirma que
     o volume sobe e **nao volta atras** (o bug do volume a oscilar).

Uso:
    python3 Test-GiroTron-Player-Clicks.py <imagem.img> [prefixo]
"""

import os
import socket
import subprocess
import sys
import time
from pathlib import Path

PROJECT = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix")
OUTDIR = PROJECT / "_tools" / "test-results"
MONITOR_SOCKET = "/tmp/girotron-mon.sock"

RED = (239, 68, 68)
YELLOW = (234, 179, 8)
GREEN_BUTTON = (34, 197, 94)
GREEN_BAR = (22, 163, 74)          # barra de volume do Player


def read_ppm(path):
    data = Path(path).read_bytes()
    fields = []
    index = 0
    while len(fields) < 4:
        while data[index:index + 1].isspace():
            index += 1
        if data[index:index + 1] == b"#":
            while data[index:index + 1] != b"\n":
                index += 1
            continue
        start = index
        while not data[index:index + 1].isspace():
            index += 1
        fields.append(data[start:index])
    index += 1
    width, height = int(fields[1]), int(fields[2])
    pixels = data[index:index + width * height * 3]
    return width, height, pixels


def find_color(pixels, width, height, color, box=None, tolerance=6):
    """(x medio, y medio, numero de pixeis) da cor indicada numa caixa."""
    xs = []
    ys = []
    x0, y0, x1, y1 = box if box else (0, 0, width, height)
    for y in range(y0, y1):
        row = y * width * 3
        for x in range(x0, x1):
            base = row + x * 3
            if (abs(pixels[base] - color[0]) <= tolerance and
                    abs(pixels[base + 1] - color[1]) <= tolerance and
                    abs(pixels[base + 2] - color[2]) <= tolerance):
                xs.append(x)
                ys.append(y)
    if not xs:
        return None
    return (sum(xs) // len(xs), sum(ys) // len(ys), len(xs))


def extent_span(pixels, width, row, color, tolerance=6):
    """(min x, max x) da linha `row` com a cor indicada (largura de uma barra)."""
    left = None
    right = None
    for x in range(width):
        base = (row * width + x) * 3
        if (abs(pixels[base] - color[0]) <= tolerance and
                abs(pixels[base + 1] - color[1]) <= tolerance and
                abs(pixels[base + 2] - color[2]) <= tolerance):
            if left is None:
                left = x
            right = x
    return left, right
    """Maior x da linha `row` com a cor indicada (fim de uma barra)."""
    right = None
    for x in range(width):
        base = (row * width + x) * 3
        if (abs(pixels[base] - color[0]) <= tolerance and
                abs(pixels[base + 1] - color[1]) <= tolerance and
                abs(pixels[base + 2] - color[2]) <= tolerance):
            right = x
    return right


class Monitor:
    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        for _ in range(60):
            try:
                self.sock.connect(path)
                break
            except OSError:
                time.sleep(0.5)
        else:
            raise SystemExit("nao consegui ligar ao monitor do QEMU")
        self.read()

    def read(self, timeout=2.0):
        self.sock.settimeout(timeout)
        data = b""
        try:
            while True:
                chunk = self.sock.recv(65536)
                if not chunk:
                    break
                data += chunk
                if b"(qemu)" in data:
                    break
        except socket.timeout:
            pass
        return data.decode(errors="replace")

    def command(self, text):
        self.sock.sendall((text + "\n").encode())
        time.sleep(0.25)
        return self.read()


def dots(ppm):
    """Posicao dos tres circulos da barra de titulo (metade de cima do ecra)."""
    width, height, pixels = read_ppm(ppm)
    found = {}
    for name, color in (("red", RED), ("yellow", YELLOW),
            ("green", GREEN_BUTTON)):
        best = None
        limit = 0
        for y in range(40, 200):
            xs = []
            for x in range(0, width):
                base = (y * width + x) * 3
                if (abs(pixels[base] - color[0]) <= 6 and
                        abs(pixels[base + 1] - color[1]) <= 6 and
                        abs(pixels[base + 2] - color[2]) <= 6):
                    xs.append(x)
            if xs and len(xs) > limit:
                limit = len(xs)
                best = (sum(xs) // len(xs), y)
        found[name] = best
    return found


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    image = argv[1]
    prefix = argv[2] if len(argv) > 2 else "clicks"
    serial = OUTDIR / (prefix + ".serial.log")
    OUTDIR.mkdir(parents=True, exist_ok=True)
    if os.path.exists(MONITOR_SOCKET):
        os.unlink(MONITOR_SOCKET)

    qemu = [
        "qemu-system-i386",
        "-name", "Computador: HP EliteDesk 705 G1,, BIOS de 2014 e Radeon R7",
        "-machine", "q35",
        "-device", "intel-hda",
        "-device", "hda-duplex",
        "-rtc", "base=localtime",
        "-m", "1024M", "-smp", "4",
        "-vga", "none", "-device", "ati-vga",
        "-drive", "file={},format=raw,if=ide,index=0,snapshot=on".format(image),
        "-boot", "order=c,menu=off",
        "-accel", "tcg,thread=multi",
        "-cpu", "Opteron_G5",
        "-device", "pci-ohci,id=ohci",
        "-device", "usb-kbd,bus=ohci.0,port=1,id=usbkbd",
        "-device", "usb-mouse,bus=ohci.0,port=2,id=usbmouse",
        "-display", "none",
        "-serial", "file:{}".format(serial),
        "-monitor", "unix:{},server,nowait".format(MONITOR_SOCKET),
        "-no-reboot",
    ]
    print("a arrancar o QEMU...")
    process = subprocess.Popen(qemu, stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL)
    monitor = None
    try:
        monitor = Monitor(MONITOR_SOCKET)

        def shot(name):
            target = OUTDIR / "{}-{}.ppm".format(prefix, name)
            time.sleep(1.0)
            monitor.command("screendump {}".format(target))
            time.sleep(1.0)
            # O ati-vga pode devolver o quadro anterior: tira-se uma segunda
            # captura e fica a ultima (a primeira "acorda" o caminho do dump).
            monitor.command("screendump {}".format(target))
            time.sleep(0.8)
            return target

        deadline = time.time() + 420
        while time.time() < deadline:
            text = serial.read_text(errors="replace") if serial.exists() else ""
            if "som de abertura" in text and "HDAudio ativo" in text:
                break
            time.sleep(3)
        print("desktop arrancado; a estabilizar...")
        time.sleep(25)

        cursor = [512, 384]

        def move_to(x, y):
            dx, dy = x - cursor[0], y - cursor[1]
            if dx or dy:
                monitor.command("mouse_move {} {}".format(dx, dy))
                cursor[0], cursor[1] = x, y
                time.sleep(0.5)

        def click(x, y):
            move_to(x, y)
            monitor.command("mouse_button 1")
            time.sleep(0.5)
            monitor.command("mouse_button 0")
            time.sleep(1.0)
            # Pequeno abanao sem botao: forca a entrega/processamento do par
            # press+release antes da captura (o desktop so trata o clique
            # quando o evento seguinte chega ao ciclo).
            monitor.command("mouse_move 2 0")
            time.sleep(0.3)
            monitor.command("mouse_move -2 0")
            time.sleep(1.2)

        results = []

        def record(label, ok, detail):
            results.append((label, ok, detail))
            print("{:<36} {} ({})".format(label, "OK" if ok else "FALHA",
                detail))

        p1 = shot("p1")
        spots = dots(p1)
        print("botoes da janela:", spots)
        if not (spots["green"] and spots["red"] and spots["yellow"]):
            print("nao encontrei os botoes em", p1)
            return 1

        click(*spots["green"])
        p2 = shot("p2")
        spots2 = dots(p2)
        record("maximizar (botao verde)",
            bool(spots2["green"]) and spots2["green"][0] < spots["green"][0] - 20,
            "verde {} -> {}".format(spots["green"], spots2["green"]))
        if spots2["green"]:
            click(*spots2["green"])
            p3 = shot("p3")
            spots3 = dots(p3)
            record("restaurar (botao verde)",
                bool(spots3["green"]) and
                abs(spots3["green"][0] - spots["green"][0]) <= 8,
                "verde {} -> {}".format(spots2["green"], spots3["green"]))

        p4a = shot("p4a")
        spots4 = dots(p4a)
        if spots4["red"]:
            click(*spots4["red"])
        p4 = shot("p4")
        spots5 = dots(p4)
        record("fechar (botao vermelho)", spots5["red"] is None,
            "depois de fechar: {}".format(spots5["red"]))

        monitor.command("sendkey alt-p")
        time.sleep(7)
        p5 = shot("p5")
        spots6 = dots(p5)
        print("botoes da janela do Player:", spots6)
        if spots6["yellow"]:
            click(*spots6["yellow"])
            p6 = shot("p6")
            spots7 = dots(p6)
            record("minimizar (botao amarelo)", spots7["yellow"] is None,
                "depois de minimizar: {}".format(spots7["yellow"]))

        monitor.command("sendkey alt-p")
        time.sleep(7)
        p7 = shot("p7")
        width, height, pixels = read_ppm(p7)
        # A barra de volume e a unica faixa verde da janela do Player. Se o
        # volume estiver a 0% nao ha verde: nesse caso localiza-se a barra de
        # progresso (rosa) e conta-se 44 px para baixo (progresso y+74, volume
        # y+118 na janela).
        bar = find_color(pixels, width, height, GREEN_BAR, (0, 100, width, 700))
        if bar is None:
            progress = find_color(pixels, width, height, (219, 39, 119),
                (0, 100, width, 700))
            if progress:
                bar = (progress[0], progress[1] + 44, 0)
        if bar is None:
            record("barra de volume encontrada", False, "nao encontrada")
        else:
            row = bar[1]
            left, right_end = extent_span(pixels, width, row, (226, 232, 240))
            print("barra de volume: verde em {}, fundo de {} a {}".format(
                bar, left, right_end))
            # O botao "+" fica logo a direita do fim da barra (+17 px).
            plus = ((right_end + 17) if right_end else (bar[0] + 120), row)
            for _ in range(3):
                click(*plus)
            p8 = shot("p8")
            width, height, pixels = read_ppm(p8)
            bar8 = find_color(pixels, width, height, GREEN_BAR,
                (0, 100, width, 700))
            time.sleep(5)
            p9 = shot("p9")
            width, height, pixels = read_ppm(p9)
            bar9 = find_color(pixels, width, height, GREEN_BAR,
                (0, 100, width, 700))
            record("volume sobe com os cliques",
                bool(bar8) and bar8[2] > bar[2] + 4,
                "pixeis verdes na barra {} -> {}".format(bar[2],
                    bar8[2] if bar8 else None))
            record("volume mantem-se (nao oscila)",
                bool(bar8) and bool(bar9) and abs(bar9[2] - bar8[2]) <= 3,
                "pixeis verdes depois de 5 s: {} -> {}".format(
                    bar8[2] if bar8 else None, bar9[2] if bar9 else None))

            # Reproducao: o som novo tem 7,5 s, por isso 6 s depois de comecar a
            # barra de progresso (rosa) tem de estar *a meio* (e nao cheia, como
            # ficaria com o som antigo de 2,7 s, nem a zero).
            monitor.command("sendkey spc")
            time.sleep(1.0)
            shot("p10")
            time.sleep(5.0)
            p11 = shot("p11")
            width, height, pixels = read_ppm(p11)
            pink_row = find_color(pixels, width, height, (219, 39, 119),
                (0, 100, width, 700))
            ratio = None
            if pink_row:
                span = extent_span(pixels, width, pink_row[1], (226, 232, 240))
                fill_left, fill_right = extent_span(pixels, width, pink_row[1],
                    (219, 39, 119))
                if span[0] is not None and span[1] is not None and \
                        fill_left is not None and fill_right is not None:
                    total = span[1] - span[0]
                    filled = fill_right - span[0]
                    if total > 0:
                        ratio = filled / total
            record("som de abertura novo a tocar (7,5 s)",
                ratio is not None and 0.05 < ratio < 0.90,
                "progresso a 6 s: {}".format(
                    "{:.0%}".format(ratio) if ratio is not None else "?"))

        print("--- resumo ---")
        for label, ok, detail in results:
            print("  [{}] {} -- {}".format("OK" if ok else "!!", label, detail))
        return 0 if all(ok for _, ok, _ in results) else 1
    finally:
        if monitor is not None:
            try:
                monitor.command("quit")
            except Exception:
                pass
        time.sleep(2)
        if process.poll() is None:
            process.kill()


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))