#!/usr/bin/env python3
"""Harness visivel: lanca o QEMU, escolhe o menu de arranque e valida.

Porque a QMP so aceita um cliente, este script LANCA o QEMU e fica dono da QMP:
assim consegue esperar pelo menu interactivo do monitor de arranque MINIX e
enviar as teclas com a temporizacao certa (tecla qualquer -> esperar -> numero
da opcao -> esperar -> ENTER). Sem isto o numero era consumido antes de o menu
existir e o monitor escolhia a opcao 1 por omissao.

Validacao (regras do projeto): QEMU visivel (sdl), alvo HP EliteDesk 705 G1
(q35, Opteron_G5, ati-vga, 4 vCPU, 1 GiB); depois do VBE espera-se o desktop;
tira-se duas capturas com uma tecla pelo meio para provar que a interface nao
esta congelada; se a tela ficar preta o QEMU e encerrado e o teste e FALHA.

Uso:
    python _tools/Run-GiroTron-Visible-BootMenu.py \
        --image _tools/downloads/girotron-pae-v87-v69-usb-ps2.img \
        --prefix _tools/test-results/run-bootmenu \
        --usb-controller ohci --ps2 --menu-key 3
"""

import argparse
import json
import os
import socket
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_QEMU = r"C:\Program Files\qemu\qemu-system-i386.exe"
TITLE = "Computador: HP EliteDesk 705 G1 - BIOS 2014 - Radeon R7"


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


class Qmp:
    def __init__(self, host, port, timeout=20.0):
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.sock.settimeout(timeout)
        self.buffer = b""
        self._greeting()
        self.execute("qmp_capabilities")

    def _read_message(self):
        while True:
            end = self.buffer.find(b"\r\n")
            if end >= 0:
                line = self.buffer[:end]
                self.buffer = self.buffer[end + 2:]
                if not line.strip():
                    continue
                return json.loads(line.decode("utf-8"))
            chunk = self.sock.recv(4096)
            if not chunk:
                raise RuntimeError("QMP connection closed")
            self.buffer += chunk

    def _greeting(self):
        while True:
            message = self._read_message()
            if "QMP" in message:
                return

    def execute(self, command, **arguments):
        payload = {"execute": command}
        if arguments:
            payload["arguments"] = arguments
        self.sock.sendall((json.dumps(payload) + "\r\n").encode("utf-8"))
        while True:
            message = self._read_message()
            if "return" in message or "error" in message:
                return message

    def sendkey(self, key, hold_ms=200):
        return self.execute(
            "human-monitor-command",
            **{"command-line": "sendkey {} {}".format(key, hold_ms)})

    def screendump(self, path):
        return self.execute(
            "human-monitor-command",
            **{"command-line": "screendump " + str(path)})

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


def ppm_nonblack_fraction(path):
    """Fracao de pixels nao-pretos de um PPM binario P6 (0.0 se ilegivel)."""
    try:
        data = Path(path).read_bytes()
    except OSError:
        return None
    if not data.startswith(b"P6"):
        return None
    index = 2
    tokens = []

    def skip_ws(i):
        while i < len(data) and data[i] in b" \t\r\n\v\f":
            i += 1
        return i

    index = skip_ws(index)
    while len(tokens) < 3:
        start = index
        while index < len(data) and data[index] not in b" \t\r\n\v\f":
            index += 1
        tokens.append(data[start:index])
        index = skip_ws(index)
    try:
        width, height, maxv = (int(t) for t in tokens)
    except ValueError:
        return None
    if maxv != 255 or width <= 0 or height <= 0:
        return None
    pixels = data[index:]
    total = width * height
    step = max(1, total // 100000)
    nonblack = 0
    sampled = 0
    for p in range(0, total, step):
        o = p * 3
        if o + 2 >= len(pixels):
            break
        sampled += 1
        if pixels[o] or pixels[o + 1] or pixels[o + 2]:
            nonblack += 1
    return nonblack / max(1, sampled)


def build_qemu_args(args, paths):
    machine = "q35" if args.ps2 else "q35,i8042=off"
    controller = {"ohci": "pci-ohci,id=ohci", "xhci": "qemu-xhci,id=xhci",
                  "uhci": "piix3-usb-uhci,id=uhci",
                  "ehci": "usb-ehci,id=ehci"}[args.usb_controller]
    bus = {"ohci": "ohci.0", "xhci": "xhci.0", "uhci": "uhci.0",
           "ehci": "ehci.0"}[args.usb_controller]
    cmd = [
        args.qemu, "-name", TITLE, "-machine", machine,
        "-rtc", "base=localtime", "-m", "1024M", "-smp", "4",
        "-vga", "none", "-device", "ati-vga",
        "-drive", "file={},format=raw,if=ide,index=0,snapshot=on".format(
            args.image),
        "-boot", "order=c,menu=off", "-accel", "tcg,thread=multi",
        "-device", controller, "-cpu", "Opteron_G5",
        "-device", "usb-kbd,bus={},port=1,id=usbkbd".format(bus),
        "-device", "usb-mouse,bus={},port=2,id=usbmouse".format(bus),
        "-display", "sdl",
        "-serial", "file:{}".format(paths["serial"]),
        "-monitor", "none",
        "-qmp", "tcp:127.0.0.1:{},server=on,wait=off".format(args.qmp_port),
        "-S", "-no-reboot", "-no-shutdown",
        "-debugcon", "file:{}".format(paths["debugcon"]),
        "-global", "isa-debugcon.iobase=0xe9",
    ]
    return cmd


def run_boot_menu(qmp, menu_key, menu_delay, rounds):
    """Espera pelo menu e escolhe a opcao: tecla -> esperar -> numero -> ENTER."""
    print("a aguardar o menu de arranque ({} s)...".format(menu_delay),
          flush=True)
    time.sleep(menu_delay)
    for attempt in range(rounds):
        qmp.sendkey("spc")
        time.sleep(2.0)
        qmp.sendkey(menu_key)
        time.sleep(1.0)
        qmp.sendkey("enter")
        print("menu tentativa {}: spc,{},enter".format(attempt + 1, menu_key),
              flush=True)
        time.sleep(3.0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default=DEFAULT_QEMU)
    parser.add_argument("--image", required=True, type=Path)
    parser.add_argument("--prefix", required=True, type=Path)
    parser.add_argument("--menu-key", default=None,
                        help="numero da opcao; omitir para arrancar o default")
    parser.add_argument("--usb-controller", default="ohci",
                        choices=("ohci", "xhci", "uhci", "ehci"))
    parser.add_argument("--ps2", action="store_true",
                        help="mantem o i8042 ligado (emulacao PS/2)")
    parser.add_argument("--menu-delay", type=float, default=6.0)
    parser.add_argument("--menu-rounds", type=int, default=4)
    parser.add_argument("--max-seconds", type=int, default=480)
    parser.add_argument("--post-visible-seconds", type=int, default=60)
    parser.add_argument("--qmp-port", type=int, default=0)
    args = parser.parse_args()

    if not args.image.is_file():
        sys.stderr.write("imagem nao encontrada: {}\n".format(args.image))
        return 2
    args.qmp_port = args.qmp_port or free_port()

    prefix = args.prefix
    prefix.parent.mkdir(parents=True, exist_ok=True)
    paths = {
        "serial": str(prefix) + ".serial.log",
        "debugcon": str(prefix) + ".debugcon.log",
        "results": str(prefix) + ".results.txt",
        "command": str(prefix) + ".qemu-command.txt",
        "before": str(prefix) + ".before.ppm",
        "after": str(prefix) + ".after.ppm",
        "frame": str(prefix) + ".frame.ppm",
    }
    for key in ("serial", "debugcon"):
        try:
            os.unlink(paths[key])
        except OSError:
            pass

    command = build_qemu_args(args, paths)
    Path(paths["command"]).write_text(json.dumps(command, indent=2),
                                      encoding="utf-8")
    print("imagem : {}".format(args.image), flush=True)
    print("qmp    : {}".format(args.qmp_port), flush=True)

    started = time.time()
    with open(str(prefix) + ".out.log", "wb") as out, \
            open(str(prefix) + ".err.log", "wb") as err:
        process = subprocess.Popen(command, stdout=out, stderr=err)

    result = {
        "status": "incomplete",
        "visible": False,
        "post_visible_seconds": 0,
        "screenshots_differ": False,
        "menu_key": args.menu_key,
        "usb_controller": args.usb_controller,
        "i8042": "on" if args.ps2 else "off",
        "image": str(args.image),
    }
    qmp = None
    try:
        last_error = None
        for _attempt in range(40):
            try:
                qmp = Qmp("127.0.0.1", args.qmp_port)
                break
            except OSError as problem:
                last_error = problem
                if process.poll() is not None:
                    break
                time.sleep(0.5)
        if qmp is None:
            raise RuntimeError("QMP indisponivel: {}".format(last_error))
        qmp.execute("cont")
        if args.menu_key:
            run_boot_menu(qmp, args.menu_key, args.menu_delay,
                          args.menu_rounds)
        else:
            print("sem teclas de menu: arranca o default=1", flush=True)

        deadline = started + args.max_seconds
        visible_since = None
        vbe_seconds = None
        black_since = None
        last_black_seconds = 0.0
        while time.time() < deadline:
            if process.poll() is not None:
                result["status"] = "qemu_exited"
                break
            try:
                qmp.screendump(paths["frame"])
            except Exception as problem:  # noqa: BLE001
                result["status"] = "qmp_error: {}".format(problem)
                break
            fraction = ppm_nonblack_fraction(paths["frame"])
            now = time.time()
            if fraction is not None and fraction > 0.001 and vbe_seconds is None:
                vbe_seconds = int(now - started)
                print("VBE apos {} s (fracao nao-preta {:.3f})".format(
                    vbe_seconds, fraction), flush=True)
            if fraction is not None and fraction > 0.05:
                black_since = None
                if visible_since is None:
                    visible_since = now
                    print("interface visivel (fracao {:.3f}); a confirmar "
                          "{} s".format(fraction,
                                        args.post_visible_seconds), flush=True)
                if now - visible_since >= args.post_visible_seconds:
                    result["visible"] = True
                    result["post_visible_seconds"] = int(now - visible_since)
                    break
            else:
                if visible_since is not None:
                    # A interface ja tinha aparecido e voltou a escurecer.
                    result["status"] = "interface_went_black"
                    visible_since = None
                if vbe_seconds is not None:
                    if black_since is None:
                        black_since = now
                    last_black_seconds = now - black_since
                    if last_black_seconds >= args.post_visible_seconds:
                        result["status"] = "black_after_vbe"
                        print("tela preta {} s apos o VBE; a encerrar".format(
                            int(last_black_seconds)), flush=True)
                        break
            time.sleep(5.0)
        result["vbe_seconds"] = vbe_seconds
        result["black_after_vbe_seconds"] = int(last_black_seconds)

        if result["visible"]:
            qmp.screendump(paths["before"])
            time.sleep(1.0)
            qmp.sendkey("tab")
            time.sleep(2.0)
            qmp.screendump(paths["after"])
            try:
                before = Path(paths["before"]).read_bytes()
                after = Path(paths["after"]).read_bytes()
                result["screenshots_differ"] = before != after
            except OSError:
                result["screenshots_differ"] = False
            result["status"] = ("visible_keyboard_change"
                                if result["screenshots_differ"]
                                else "visible_no_change")
        elif result["status"] == "incomplete":
            result["status"] = "no_visible_interface"
    finally:
        if qmp is not None:
            qmp.close()
        if process.poll() is None:
            process.kill()
            try:
                process.wait(timeout=10)
            except subprocess.SubprocessError:
                pass
        result["elapsed_seconds"] = int(time.time() - started)

    lines = ["status={}".format(result["status"])]
    for key in ("visible", "post_visible_seconds", "screenshots_differ",
                "vbe_seconds", "black_after_vbe_seconds",
                "menu_key", "usb_controller", "i8042", "image",
                "elapsed_seconds"):
        lines.append("{}={}".format(key, result.get(key)))
    text = "\n".join(lines) + "\n"
    Path(paths["results"]).write_text(text, encoding="utf-8")
    print(text, flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
