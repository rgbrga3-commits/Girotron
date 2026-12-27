#!/usr/bin/env python3
"""Arranque USB/BIOS do GiroTron no QEMU, headless, com capturas.

A imagem 15b e um hibrido CD/USB: tem de arrancar como usb-storage (ver
CAMINHO-DAS-PEDRAS-PENDRIVE.md). Arrancada como disco IDE o bootstrap nao
le o CD e o ecra fica preto -- preto que nao prova nada sobre o desktop.

Uso: python _tools/tmp-qemu-usbboot.py <imagem.img> <prefixo> [segundos]
"""
import json
import socket
import subprocess
import sys
import time
from pathlib import Path

QEMU = r"C:\Program Files\qemu\qemu-system-i386.exe"


def free_port():
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


class Qmp(object):
    def __init__(self, port, timeout=30.0):
        deadline = time.time() + 20
        while True:
            try:
                self.sock = socket.create_connection(("127.0.0.1", port), 5)
                break
            except OSError:
                if time.time() > deadline:
                    raise
                time.sleep(0.5)
        self.sock.settimeout(timeout)
        self.buffer = b""
        self._greeting()

    def _greeting(self):
        while True:
            message = self.message()
            if "QMP" in message:
                return

    def message(self):
        while b"\n" not in self.buffer:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise RuntimeError("QMP closed")
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b"\n", 1)
        return json.loads(line.decode("utf-8", "replace"))

    def execute(self, command, **arguments):
        payload = {"execute": command}
        if arguments:
            payload["arguments"] = arguments
        self.sock.sendall((json.dumps(payload) + "\n").encode())
        while True:
            answer = self.message()
            if "return" in answer or "error" in answer:
                return answer

    def hmp(self, line):
        return self.execute("human-monitor-command", **{"command-line": line})

def convert(shots):
    try:
        from PIL import Image
    except ImportError:
        print("PIL ausente: ficam os PPM")
        return
    for path in shots:
        try:
            with Image.open(str(path)) as handle:
                handle.save(str(path.with_suffix(".png")))
        except OSError as problem:
            print("png {}: {}".format(path.name, problem))


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    image = Path(sys.argv[1]).resolve()
    prefix = Path(sys.argv[2])
    total = float(sys.argv[3]) if len(sys.argv) > 3 else 240.0
    prefix.parent.mkdir(parents=True, exist_ok=True)
    serial = Path(str(prefix) + ".serial.log")
    port = free_port()
    command = [
        QEMU, "-name", "GiroTronUSB", "-machine", "pc", "-m", "1024",
        "-drive", "if=none,id=u,format=raw,file={}{}".format(
            image.as_posix(),
            "" if (len(sys.argv) > 4 and sys.argv[4] == "rw")
            else ",snapshot=on"),
        "-device", "piix3-usb-uhci",
        "-device", "usb-storage,drive=u,bootindex=0",
        "-display", "none",
        "-serial", "file:{}".format(serial.as_posix()),
        "-monitor", "none",
        "-qmp", "tcp:127.0.0.1:{},server=on,wait=off".format(port),
        "-S", "-no-reboot",
    ]
    Path(str(prefix) + ".qemu-command.txt").write_text(
        json.dumps(command, indent=2), encoding="utf-8")
    print("image : {}".format(image), flush=True)
    process = subprocess.Popen(command, stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL)
    shots = []
    started = time.time()
    qmp = None
    try:
        qmp = Qmp(port, timeout=180.0)
        qmp.execute("qmp_capabilities")
        qmp.execute("cont")
        next_shot = 60.0
        while True:
            elapsed = time.time() - started
            if elapsed >= total:
                break
            if elapsed >= next_shot:
                path = Path("{}.t{:03d}.ppm".format(prefix, int(next_shot)))
                qmp.hmp("screendump " + path.as_posix())
                shots.append(path)
                print("shot {:03.0f}s -> {}".format(elapsed, path.name),
                      flush=True)
                next_shot += 60.0
            if process.poll() is not None:
                print("QEMU exited early: {}".format(process.returncode))
                break
            time.sleep(1.0)
    finally:
        try:
            if qmp is not None:
                qmp.execute("quit")
        except Exception:
            pass
        try:
            process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            process.kill()
    print("serial bytes: {}".format(
        serial.stat().st_size if serial.exists() else 0), flush=True)
    convert(shots)
    print("shots: {}".format(len(shots)), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
