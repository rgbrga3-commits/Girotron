#!/usr/bin/env python3
"""Execucao do QEMU (perfil HP EliteDesk 705 G1) para ler o ecra do GiroTron.

Arranca a imagem com o disco de teste PS1/PS2 (`Make-GiroTron-Data-Disks.sh`),
espera pelo desktop e guarda capturas (PPM + PNG) da pagina inicial -- as linhas
`EOLITA:` / `VOLUMES:` / `SONDA` da instrumentacao -- e das unidades abertas no
Eolita, para leitura sem OCR.

Nao faz assercoes: e a ferramenta de diagnostico (`USB-ERROS-E-RESOLUCOES.md`
§35). O teste com assercoes e o `Test-GiroTron-Eolita-FatNtfs.py`.

Uso:
    python3 Capture-GiroTron-Sonda-Screen.py <imagem.img> [prefixo]

O prefixo (omissao `sonda`) nomeia as capturas em `test-results/`; use outro
(ex. `probe`) para nao sobrepor as capturas de uma corrida anterior.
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
DISK_IMAGE = "/tmp/girotron-hd-ps1ps2.img"
PREFIX = "sonda"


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
        time.sleep(0.4)
        return self.read()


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


def crop(ppm, name, box):
    width, height, pixels = read_ppm(ppm)
    x0, y0, x1, y1 = box
    x1 = min(x1, width)
    y1 = min(y1, height)
    rows = bytearray()
    for y in range(y0, y1):
        rows += pixels[(y * width + x0) * 3:(y * width + x1) * 3]
    target = OUTDIR / "{}-{}.ppm".format(PREFIX, name)
    with open(str(target), "wb") as handle:
        handle.write("P6\n{} {}\n255\n".format(x1 - x0, y1 - y0).encode())
        handle.write(bytes(rows))
    subprocess.run(["python3", str(PROJECT / "_tools" / "PpmToPng.py"),
        str(target)], check=True)
    return target
def main(argv):
    global PREFIX

    image = argv[1] if len(argv) > 1 else "/tmp/girotron-15b-eolita-sonda.img"
    if len(argv) > 2:
        PREFIX = argv[2]
    serial = OUTDIR / (PREFIX + ".serial.log")
    OUTDIR.mkdir(parents=True, exist_ok=True)
    if os.path.exists(MONITOR_SOCKET):
        os.unlink(MONITOR_SOCKET)
    if not os.path.exists(DISK_IMAGE):
        raise SystemExit("falta o disco de teste (Make-GiroTron-Data-Disks.sh)")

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
    print("a arrancar o QEMU...")
    err = open(str(OUTDIR / (PREFIX + ".qemu.err")), "w")
    process = subprocess.Popen(qemu, stdout=subprocess.DEVNULL, stderr=err)
    time.sleep(5)
    if process.poll() is not None:
        raise SystemExit("o QEMU saiu logo no arranque: ver {}.qemu.err"
            .format(PREFIX))
    monitor = None
    try:
        monitor = Monitor(MONITOR_SOCKET)
        deadline = time.time() + 420
        while time.time() < deadline:
            text = serial.read_text(errors="replace") if serial.exists() else ""
            if "som de abertura" in text:
                break
            time.sleep(3)
        print("desktop arrancado; a esperar a sonda (+40 s)...")
        time.sleep(40)

        def shot(name):
            target = OUTDIR / "{}-{}.ppm".format(PREFIX, name)
            monitor.command("screendump {}".format(target))
            time.sleep(1.2)
            monitor.command("screendump {}".format(target))
            time.sleep(1.0)
            return target

        def key(name, delay=0.8):
            monitor.command("sendkey {}".format(name))
            time.sleep(delay)

        def jump_to(index):
            """TAB (foco nas unidades) + HOME + DOWN x index + ENTER (monta)."""
            key("tab", 0.6)
            key("home", 0.6)
            for _ in range(index):
                key("down", 0.4)
            key("ret", 0.8)
            time.sleep(3.5)

        home = shot("p1-home")
        crop(home, "home-linhas", (100, 455, 940, 585))
        time.sleep(70)
        home2 = shot("p2-home-retry")
        crop(home2, "home2-linhas", (100, 455, 940, 585))

        # Abre o Eolita pelo dock: TAB (foco na 1a letra) + RIGHT (letra E) +
        # ENTER. As particoes de dados do disco extra sao c0d1p1 (FAT32) e
        # c0d1p2 (NTFS) nas posicoes 7 e 8 do painel Goto.
        key("tab", 1.5)
        key("right", 1.5)
        key("ret", 4.0)
        eolita = shot("p4-eolita")
        crop(eolita, "goto-0", (100, 110, 300, 350))
        # ENTER numa unidade sem driver era o caso que congelava o desktop (§33).
        # A posicao 2 e a primeira particao do 1.o disco (no QEMU da ENXIO) e a
        # captura seguinte, 25 s depois, mostra se o relogio da barra avancou --
        # prova de que a interface continua viva com o open direto (1.a
        # implementacao).
        for index in (2, 7, 8):
            jump_to(index)
            full = shot("fonte-{}".format(index))
            subprocess.run(["python3", str(PROJECT / "_tools" / "PpmToPng.py"),
                str(full)], check=True)
            # A razao de uma unidade que nao abriu (mensagem da sonda de
            # unidade) e desenhada na lista, porque a linha de estado da janela
            # encosta ao fundo do ecra: e esta a caixa que interessa recortar.
            crop(full, "lista-{}".format(index), (130, 300, 900, 360))
            if index == 2:
                time.sleep(25)
                depois = shot("fonte-2-depois")
                subprocess.run(["python3",
                    str(PROJECT / "_tools" / "PpmToPng.py"), str(depois)],
                    check=True)
        monitor.command("quit")
    finally:
        time.sleep(2)
        if process.poll() is None:
            process.kill()
    print("capturas em {}".format(OUTDIR))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

