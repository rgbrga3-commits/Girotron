#!/usr/bin/env python3
"""Arranque USB do GiroTron no QEMU em modo VISIVEL, com capturas e teclas.

A imagem 15b e um hibrido CD/USB: arranca como usb-storage (ver
CAMINHO-DAS-PEDRAS-PENDRIVE.md). Aqui o pendrive vai no xHCI, na porta 1, e
a seguir vao teclado e rato USB: o desktop exige /dev/kbdmux E /dev/mousemux
para pintar, e sem rato a interface fica preta.

Uso: python _tools/tmp-qemu-visible.py <imagem.img> <prefixo> [segundos] [display]
"""
import json
import socket
import subprocess
import sys
import time
from pathlib import Path

QEMU = r"C:\Program Files\qemu\qemu-system-i386.exe"
TECLAS = [(600.0, "ret 200"), (720.0, "a 200"), (840.0, "b 200"),
          (960.0, "ret 200"), (1080.0, "a 200"), (1200.0, "space 200"),
          (1320.0, "ret 200"), (1440.0, "tab 200"), (1560.0, "ret 200")]


def free_port():
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


class Qmp(object):
    def __init__(self, port, timeout=180.0):
        deadline = time.time() + 30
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
        while True:
            message = self.message()
            if "QMP" in message:
                break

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

def convert(paths):
    try:
        from PIL import Image
    except ImportError:
        return
    for path in paths:
        try:
            with Image.open(str(path)) as handle:
                handle.save(str(path.with_suffix(".png")))
        except OSError as problem:
            print("png {}: {}".format(path.name, problem), flush=True)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    image = Path(sys.argv[1]).resolve()
    prefix = Path(sys.argv[2])
    total = float(sys.argv[3]) if len(sys.argv) > 3 else 660.0
    display = sys.argv[4] if len(sys.argv) > 4 else "sdl"
    prefix.parent.mkdir(parents=True, exist_ok=True)
    port = free_port()
    command = [
        QEMU, "-name", "GiroTron visivel", "-machine", "pc", "-m", "1024",
        "-accel", "tcg,thread=multi",
        "-boot", "order=c,menu=off",
        "-drive", "if=none,id=u,format=raw,file={},snapshot=on".format(
            image.as_posix()),
        "-device", "piix3-usb-uhci,id=uhci",
        "-device", "usb-storage,drive=u,bootindex=0,bus=uhci.0,port=1,"
                   "id=usbstick",
        "-device", "qemu-xhci,id=xhci,p2=4,p3=0",
        "-device", "usb-kbd,bus=xhci.0,port=1,id=usbkbd",
        "-device", "usb-mouse,bus=xhci.0,port=2,id=usbmouse",
        "-display", display,
        "-monitor", "none",
        "-qmp", "tcp:127.0.0.1:{},server=on,wait=off".format(port),
        "-S", "-no-reboot",
    ]
    Path(str(prefix) + ".qemu-command.txt").write_text(
        json.dumps(command, indent=2), encoding="utf-8")
    print("imagem : {}".format(image), flush=True)
    print("display: {}  total: {}s".format(display, int(total)), flush=True)
    process = subprocess.Popen(command, stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL)
    shots = []
    started = time.time()
    qmp = None
    try:
        qmp = Qmp(port)
        qmp.execute("qmp_capabilities")
        qmp.execute("cont")
        next_shot = 300.0
        pending = list(TECLAS)
        while True:
            elapsed = time.time() - started
            if elapsed >= total:
                break
            if elapsed >= next_shot:
                path = Path("{}.t{:03d}.ppm".format(prefix, int(next_shot)))
                qmp.hmp("screendump " + path.as_posix())
                shots.append(path)
                print("captura {:.0f}s -> {}".format(elapsed, path.name),
                      flush=True)
                next_shot += 300.0
            while pending and elapsed >= pending[0][0]:
                _, keys = pending.pop(0)
                print("teclas {:.0f}s: {}".format(elapsed, keys), flush=True)
                qmp.hmp("sendkey " + keys)
            if process.poll() is not None:
                print("QEMU terminou: {}".format(process.returncode),
                      flush=True)
                break
            time.sleep(1.0)
    except Exception as problem:
        print("erro no ciclo: {!r}".format(problem), flush=True)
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
    convert(shots)
    print("capturas: {}".format(len(shots)), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
