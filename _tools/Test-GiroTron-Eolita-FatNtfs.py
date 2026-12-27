#!/usr/bin/env python3
"""Teste do Eolita com um disco de HD com PS1 (FAT32) e PS2 (NTFS) no QEMU.

Constroi (_tools/Make-GiroTron-Data-Disks.sh) um disco MBR com duas particoes
primarias -- PS1 = FAT32, PS2 = NTFS, com pastas e ficheiros em ambas -- e
entrega-o ao QEMU como disco extra: o MINIX expoe-o como /dev/c0d1 com
/dev/c0d1p1 e /dev/c0d1p2, exatamente o caso do PC real.

O teste abre o Eolita, passa o foco para o contentor das unidades (TAB), vai
com as setas (HOME + DOWN) ate a particao de dados e monta cada uma com ENTER e
guarda uma captura por passo. A prova da listagem vem da contagem de pixels de
texto/pastas na lista (cores conhecidas, sem OCR) e das linhas da pagina
inicial (recorte `home-sonda`), onde a sonda de instrumentacao diz o que cada
fonte faz (tipo em /dev, errno do open, FAT, NTFS).

Uso:
    python3 Test-GiroTron-Eolita-FatNtfs.py <imagem.img> [prefixo]
"""

import os
import socket
import subprocess
import sys
import time
from pathlib import Path

PROJECT = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix")
OUTDIR = PROJECT / "_tools" / "test-results"
MONITOR_SOCKET = "/tmp/girotron-eolita-mon.sock"
# Disco unico com MBR: PS1 = FAT32 (particao 1), PS2 = NTFS (particao 2).
# No QEMU entra como index=1, logo e /dev/c0d1 -> c0d1p1 e c0d1p2 no Eolita.
DISK_IMAGE = "/tmp/girotron-hd-ps1ps2.img"

RED = (239, 68, 68)
YELLOW = (234, 179, 8)
GREEN_BUTTON = (34, 197, 94)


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
    return width, height, data[index:index + width * height * 3]


def find_color(pixels, width, height, color, box=None, tolerance=6):
    x0, y0, x1, y1 = box if box else (0, 0, width, height)
    total = 0
    for y in range(y0, y1):
        row = y * width * 3
        for x in range(x0, x1):
            base = row + x * 3
            if (abs(pixels[base] - color[0]) <= tolerance and
                    abs(pixels[base + 1] - color[1]) <= tolerance and
                    abs(pixels[base + 2] - color[2]) <= tolerance):
                total += 1
    return total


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
        time.sleep(0.3)
        return self.read()


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    image = argv[1]
    prefix = argv[2] if len(argv) > 2 else "eolita"
    serial = OUTDIR / (prefix + ".serial.log")
    OUTDIR.mkdir(parents=True, exist_ok=True)
    if os.path.exists(MONITOR_SOCKET):
        os.unlink(MONITOR_SOCKET)
    if not os.path.exists(DISK_IMAGE):
        raise SystemExit("falta o disco de teste: corre "
            "Make-GiroTron-Data-Disks.sh")

    qemu = [
        "qemu-system-i386",
        "-name", "Computador: HP EliteDesk 705 G1,, BIOS de 2014 e Radeon R7",
        "-machine", "q35",
        "-device", "intel-hda",
        "-device", "hda-duplex",
        "-rtc", "base=localtime",
        "-m", "1024M", "-smp", "4",
        "-vga", "none", "-device", "ati-vga",
        # Imagem de arranque no IDE legacy (index=0) e disco de dados (PS1
        # FAT32 + PS2 NTFS) no controlador integrado do q35 (ICH9 SATA/AHCI,
        # como o HP EliteDesk 705 G1), index=1: c0d1 no MINIX. NAO usar um
        # -device ich9-ahci extra: nesse caso o SeaBIOS deixa de arrancar da
        # imagem (a maquina fica sem output nenhum na linha serie).
        "-drive", "file={},format=raw,if=ide,index=0,snapshot=on".format(image),
        "-drive", "file={},format=raw,if=ide,index=1".format(DISK_IMAGE),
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
    print("a arrancar o QEMU (imagem + disco PS1/PS2 no AHCI)...")
    qemu_stderr = open(str(OUTDIR / (prefix + ".qemu.err")), "w")
    process = subprocess.Popen(qemu, stdout=subprocess.DEVNULL,
        stderr=qemu_stderr)
    time.sleep(5)
    if process.poll() is not None:
        qemu_stderr.close()
        raise SystemExit("o QEMU saiu logo no arranque: ver {}.qemu.err "
            "(imagem ou disco presos por outro QEMU?)".format(prefix))
    monitor = None
    try:
        monitor = Monitor(MONITOR_SOCKET)

        def shot(name, settle=1.0):
            target = OUTDIR / "{}-{}.ppm".format(prefix, name)
            time.sleep(settle)
            monitor.command("screendump {}".format(target))
            time.sleep(1.0)
            monitor.command("screendump {}".format(target))
            time.sleep(0.8)
            return target

        def key(name, delay=0.7):
            monitor.command("sendkey {}".format(name))
            time.sleep(delay)

        deadline = time.time() + 420
        while time.time() < deadline:
            text = serial.read_text(errors="replace") if serial.exists() else ""
            if "HDAudio ativo" in text and "som de abertura" in text:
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
            time.sleep(0.4)
            monitor.command("mouse_button 0")
            time.sleep(1.0)
            monitor.command("mouse_move 2 0")
            time.sleep(0.3)
            monitor.command("mouse_move -2 0")
            time.sleep(1.0)

        def has_eolita(ppm):
            """O Eolita tem o botao CR vermelho (190,18,60) na barra."""
            width, height, pixels = read_ppm(ppm)
            return find_color(pixels, width, height, (190, 18, 60),
                (0, 40, width, height - 100), tolerance=8) > 40

        # A janela do Eolita e centrada e ocupa 4/5 do ecra: com 1024x768 fica em
        # (102,58) com 819x614. A lista de ficheiros comeca em
        # x = 102 + EOLITE_LIST_X (168) = 270 e as linhas em y = 310 + 14.
        LIST_BOX = (272, 326, 906, 510)
        PAPER = (15, 23, 42)             # nome de ficheiro (texto escuro)
        FOLDER = (30, 64, 175)           # nome de pasta (azul)
        EMPTY_TEXT = (185, 28, 28)       # "pasta vazia ou sem acesso"

        def list_colors(ppm):
            """(texto, pastas, vazio) na area da lista do Eolita."""
            width, height, pixels = read_ppm(ppm)
            return (find_color(pixels, width, height, PAPER, LIST_BOX,
                    tolerance=8),
                find_color(pixels, width, height, FOLDER, LIST_BOX,
                    tolerance=8),
                find_color(pixels, width, height, EMPTY_TEXT, LIST_BOX,
                    tolerance=8))

        results = []

        def record(label, ok, detail):
            results.append((label, ok, detail))
            print("{:<46} {} ({})".format(label, "OK" if ok else "FALHA",
                detail))

        def eolita_open():
            """Abre o Eolita pelo dock, pelo teclado (TAB/RIGHT/ENTER).

            O rato do monitor do QEMU nao e fiavel: TAB poe o foco na 1a letra
            do dock e abre o submenu, RIGHT troca de letra (com os contadores a
            zero a faixa e G, E, M, P, T -- a letra E e o Eolita) e ENTER abre a
            linha realcada do submenu.
            """
            key("tab")
            time.sleep(1.5)
            shot("p2-dock", settle=0.5)
            key("right")
            time.sleep(1.5)
            shot("p3-dock-e", settle=0.5)
            key("ret")
            time.sleep(4.0)
            window = shot("p4-eolita", settle=0.5)
            if has_eolita(window):
                return window
            # Insistir: pode ser preciso outra linha do submenu.
            for _ in range(3):
                key("down")
                key("ret")
                time.sleep(4.0)
                window = shot("p4-eolita", settle=0.5)
                if has_eolita(window):
                    break
            return window

        p1 = shot("p1")

        # O Eolita abre no RAM-disk (fonte 0). O contentor das unidades esta na
        # forma da PRIMEIRA implementacao (2026-12-02): RAM-disk (posicao 0),
        # ambiente de trabalho (1) e, por disco c0d0..c0d3, as particoes
        # p0..p3 (posicoes 2..17). O disco de dados deste teste e o c0d1, logo
        # PS1 = FAT32 = c0d1p1 na posicao 7 e PS2 = NTFS = c0d1p2 na posicao 8.
        window = eolita_open()
        record("abrir o Eolita pelo dock (TAB/RIGHT/ENTER)", has_eolita(window),
            "janela do Eolita no ecra")

        def jump_to(index):
            """Foco nas unidades (TAB), HOME + DOWN x index, ENTER monta.

            E o caminho de teclado pedido: TAB da o foco ao contentor das
            unidades, as setas percorrem-no e ENTER monta a escolhida. So se usa
            DOWN: o `sendkey next` (PageDown) nao chega ao pckbd do MINIX e a
            lista ficava sempre no principio. Depois de montar, o Eolita devolve
            o foco a lista de ficheiros, pelo que cada salto comeca por TAB.

            Se a montagem FALHAR (e o caso do QEMU: `open` = ENXIO), o foco fica
            no painel das unidades e o TAB seguinte tira-o de la: nesse caso a
            captura vale como prova do estado, nao como indice fixo.
            """
            key("tab", 0.5)
            key("home", 0.5)
            for _ in range(index):
                key("down", 0.4)
            key("ret", 0.5)
            time.sleep(2.2)

        def write_ppm(path, width, height, rows):
            with open(str(path), "wb") as handle:
                handle.write("P6\n{} {}\n255\n".format(width, height).encode())
                handle.write(rows)

        def save_crop(ppm, name, box):
            """Guarda um recorte da captura (para ler paineis sem OCR).

            O recorte e pequeno (alguns KB) e e o que permite, no fim, ler o
            painel Goto (que unidade esta escolhida) e a linha de estado do
            Eolita (resultado da montagem).
            """
            width, height, pixels = read_ppm(ppm)
            x0, y0, x1, y1 = box
            x1 = min(x1, width)
            y1 = min(y1, height)
            rows = bytearray()
            for y in range(y0, y1):
                rows += pixels[(y * width + x0) * 3:(y * width + x1) * 3]
            target = OUTDIR / "{}-{}.ppm".format(prefix, name)
            write_ppm(target, x1 - x0, y1 - y0, bytes(rows))

        # Linhas da pagina inicial (instrumentacao da sonda): a prova de que a
        # lista de fontes voltou a forma da primeira implementacao e o que cada
        # fonte faz (open/FAT/NTFS).
        save_crop(p1, "home-sonda", (100, 455, 940, 585))

        # Percorrer as particoes de dados do disco extra (c0d1p1 = FAT32 e
        # c0d1p2 = NTFS, posicoes 7 e 8 do painel Goto) e guardar um recorte da
        # lista de ficheiros, do painel Goto e da linha de estado em cada passo.
        # E a prova legivel: nomes de pastas e ficheiros do PS1 (FAT32) e do PS2
        # (NTFS), que e o que o utilizador diz nao ver.
        FIRST = 7
        LAST = 8
        jump_to(FIRST)
        totals = []
        for index in range(FIRST, LAST + 1):
            if index > FIRST:
                key("tab", 0.5)
                key("down", 0.4)
                key("ret", 0.5)
                time.sleep(2.2)
            temp = shot("fonte-atual", settle=0.3)
            texto, pastas, vazio = list_colors(temp)
            totals.append((index, texto, pastas, vazio))
            save_crop(temp, "fonte-{:02d}".format(index), (108, 120, 436, 320))
            save_crop(temp, "lista-{:02d}".format(index), (266, 300, 930, 530))
            save_crop(temp, "estado-{:02d}".format(index), (108, 600, 930, 686))
            print("  fonte {:>2}: texto={:<6} pastas={:<6} vazio={}".format(
                index, texto, pastas, vazio))
            if texto > 200 and vazio == 0:
                full = OUTDIR / "{}-ecra-{:02d}.ppm".format(prefix, index)
                full.write_bytes(Path(temp).read_bytes())

        com_pastas = [item for item in totals if item[1] > 200 and item[3] == 0]
        print("listagens com conteudo: {}".format(
            [(i, t, p) for i, t, p, _v in com_pastas]))
        record("Eolita lista pastas/ficheiros em unidades do HD (PS1/PS2)",
            len(com_pastas) >= 2,
            "unidades com listagem cheia: {}".format(
                [i for i, _, _, _ in com_pastas]))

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