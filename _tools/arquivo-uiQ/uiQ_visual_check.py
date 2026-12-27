#!/usr/bin/env python3
"""Verificacao visual da imagem uiQ no QEMU (Windows).

Arranca o QEMU com a imagem, espera pelo desktop, tira uma captura, abre o modal
de reinicio (CTRL+ALT+DEL) e tira outra. As capturas ficam em PNG para poderem
ser olhadas: o que se quer provar aqui e que o CURSOR aparece por cima do modal.

Uso: uiQ_visual_check.py <imagem> <pasta-de-resultados>
"""

import json
import os
import socket
import struct
import subprocess
import sys
import time
import zlib

QEMU = r"C:\Program Files\qemu\qemu-system-i386.exe"
PORT = 45678


def ppm_to_png(ppm_path, png_path):
    with open(ppm_path, "rb") as file:
        data = file.read()
    fields = []
    index = 0
    while len(fields) < 4:
        while index < len(data) and data[index:index + 1].isspace():
            index += 1
        if data[index:index + 1] == b"#":
            while data[index:index + 1] not in (b"\n", b""):
                index += 1
            continue
        start = index
        while index < len(data) and not data[index:index + 1].isspace():
            index += 1
        fields.append(data[start:index])
    index += 1
    width = int(fields[1])
    height = int(fields[2])
    raw = data[index:]
    stride = width * 3
    scanlines = b"".join(b"\x00" + raw[row * stride:(row + 1) * stride]
                         for row in range(height))

    def chunk(kind, payload):
        body = kind + payload
        return (struct.pack(">I", len(payload)) + body +
                struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(scanlines, 6))
    png += chunk(b"IEND", b"")
    with open(png_path, "wb") as file:
        file.write(png)


class Qmp:
    def __init__(self, port):
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=30)
        self.stream = self.sock.makefile("rwb")
        self._read()
        self.execute("qmp_capabilities")

    def _read(self):
        while True:
            line = self.stream.readline()
            if not line:
                return None
            try:
                return json.loads(line)
            except ValueError:
                continue

    def execute(self, command, arguments=None):
        message = {"execute": command}
        if arguments is not None:
            message["arguments"] = arguments
        self.stream.write((json.dumps(message) + "\n").encode("utf-8"))
        self.stream.flush()
        while True:
            reply = self._read()
            if reply is None:
                return None
            if "return" in reply or "error" in reply:
                return reply

    def close(self):
        try:
            self.stream.close()
        finally:
            self.sock.close()


def main():
    if len(sys.argv) != 3:
        raise SystemExit("uso: uiQ_visual_check.py <imagem> <pasta>")
    image = os.path.abspath(sys.argv[1])
    results = os.path.abspath(sys.argv[2])
    os.makedirs(results, exist_ok=True)
    serial = os.path.join(results, "uiQ-visible.serial.log")

    args = [
        QEMU,
        "-machine", "pc",
        "-m", "512M",
        "-drive", "file={},format=raw,if=ide,index=0,snapshot=on".format(image),
        "-boot", "order=c,menu=off",
        "-vga", "std",
        "-display", "none",
        "-serial", "file:{}".format(serial),
        "-qmp", "tcp:127.0.0.1:{},server=on,wait=off".format(PORT),
    ]
    process = subprocess.Popen(args, stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL)
    try:
        qmp = None
        for _ in range(40):
            try:
                qmp = Qmp(PORT)
                break
            except OSError:
                time.sleep(0.5)
        if qmp is None:
            raise SystemExit("QMP nao respondeu")

        # Espera pelo desktop: a mensagem sai no serial quando o frame sai.
        deadline = time.time() + 240
        while time.time() < deadline:
            if os.path.exists(serial):
                with open(serial, "r", errors="replace") as file:
                    if "Desktop ativo" in file.read():
                        break
            time.sleep(3)
        else:
            print("aviso: nao vi 'Desktop ativo' no serial")
        time.sleep(3)

        # Rato para o meio do ecra (relativo): prova que o cursor anda.
        qmp.execute("input-send-event", {"events": [
            {"type": "rel", "data": {"axis": "x", "value": 512}},
            {"type": "rel", "data": {"axis": "y", "value": 380}},
        ]})
        time.sleep(1)
        desktop = os.path.join(results, "uiQ-desktop.ppm")
        qmp.execute("screendump", {"filename": desktop})
        time.sleep(1)
        ppm_to_png(desktop, os.path.join(results, "uiQ-desktop.png"))

        # 1) CLIQUE: ir a letra G do dock e clicar (abre o submenu).
        qmp.execute("input-send-event", {"events": [
            {"type": "rel", "data": {"axis": "x", "value": -150}},
            {"type": "rel", "data": {"axis": "y", "value": 335}},
        ]})
        time.sleep(0.6)
        qmp.execute("input-send-event", {"events": [
            {"type": "btn", "data": {"down": True, "button": "left"}},
        ]})
        time.sleep(0.15)
        qmp.execute("input-send-event", {"events": [
            {"type": "btn", "data": {"down": False, "button": "left"}},
        ]})
        time.sleep(1.5)
        menu = os.path.join(results, "uiQ-submenu.ppm")
        qmp.execute("screendump", {"filename": menu})
        time.sleep(1)
        ppm_to_png(menu, os.path.join(results, "uiQ-submenu.png"))

        # 2) ARRASTAR: pegar na barra de titulo e mover a janela.
        qmp.execute("input-send-event", {"events": [
            {"type": "rel", "data": {"axis": "x", "value": 150}},
            {"type": "rel", "data": {"axis": "y", "value": -630}},
        ]})
        time.sleep(0.6)
        qmp.execute("input-send-event", {"events": [
            {"type": "btn", "data": {"down": True, "button": "left"}},
        ]})
        time.sleep(0.3)
        for _ in range(4):
            qmp.execute("input-send-event", {"events": [
                {"type": "rel", "data": {"axis": "x", "value": -40}},
                {"type": "rel", "data": {"axis": "y", "value": 60}},
            ]})
            time.sleep(0.15)
        qmp.execute("input-send-event", {"events": [
            {"type": "btn", "data": {"down": False, "button": "left"}},
        ]})
        time.sleep(1.5)
        dragged = os.path.join(results, "uiQ-arrasto.ppm")
        qmp.execute("screendump", {"filename": dragged})
        time.sleep(1)
        ppm_to_png(dragged, os.path.join(results, "uiQ-arrasto.png"))

        # 3) MODAL: CTRL+ALT+DEL (com tempo de retencao para as teclas serem
        #    vistas como premidas ao mesmo tempo).
        qmp.execute("send-key", {"keys": [
            {"type": "qcode", "data": "ctrl"},
            {"type": "qcode", "data": "alt"},
            {"type": "qcode", "data": "delete"},
        ], "hold-time": 150})
        time.sleep(3)
        modal = os.path.join(results, "uiQ-modal.ppm")
        qmp.execute("screendump", {"filename": modal})
        time.sleep(1)
        ppm_to_png(modal, os.path.join(results, "uiQ-modal.png"))

        # 4) O cursor DENTRO do modal: e esta a prova que conta -- com a caixa
        #    aberta, a seta tem de aparecer por cima dela (e nao escondida).
        qmp.execute("input-send-event", {"events": [
            {"type": "rel", "data": {"axis": "x", "value": -260}},
        ]})
        time.sleep(1.5)
        over = os.path.join(results, "uiQ-cursor-sobre-modal.ppm")
        qmp.execute("screendump", {"filename": over})
        time.sleep(1)
        ppm_to_png(over, os.path.join(results, "uiQ-cursor-sobre-modal.png"))
        qmp.close()
        print("capturas: uiQ-desktop.png, uiQ-submenu.png, uiQ-arrasto.png, "
            "uiQ-modal.png")
    finally:
        process.terminate()
        try:
            process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            process.kill()


if __name__ == "__main__":
    main()