#!/usr/bin/env python3
"""Forca a escolha do menu de arranque MINIX via QMP (script externo).

O monitor de arranque MINIX mostra a contagem:

    Choose an option; RETURN for default; SPACE to stop countdown.

A primeira tecla TEM de parar a contagem. Se for uma tecla valida escolhe logo
a opcao; se for invalida (SPACE) cai no menu interactivo e so depois se digita
o numero. Este script espera o menu aparecer, para a contagem com SPACE e so
entao envia o numero + RETURN, repetindo a sequencia (o arranque pode ainda
estar a inicializar o video/USB quando a primeira tentativa ocorre).

Uso:
    python _tools/Send-GiroTron-BootMenu.py --qmp-port 55555 --menu-key 3 \
        --startup-delay 8 --rounds 4

O QEMU tem de ja estar a correr com `-qmp tcp:127.0.0.1:<porta>,server=on`.
"""

import argparse
import json
import socket
import time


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
        self.execute("human-monitor-command",
                     **{"command-line": "sendkey {} {}".format(key, hold_ms)})

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qmp-host", default="127.0.0.1")
    parser.add_argument("--qmp-port", type=int, required=True)
    parser.add_argument("--menu-key", required=True,
                        help="numero da opcao do menu (ex.: 3)")
    parser.add_argument("--startup-delay", type=float, default=8.0,
                        help="segundos a esperar antes da 1a tentativa")
    parser.add_argument("--rounds", type=int, default=4,
                        help="numero de repeticoes da sequencia")
    parser.add_argument("--round-gap", type=float, default=3.0)
    args = parser.parse_args()

    qmp = Qmp(args.qmp_host, args.qmp_port)
    try:
        print("a aguardar o menu de arranque ({} s)".format(
            args.startup_delay), flush=True)
        time.sleep(args.startup_delay)
        for attempt in range(args.rounds):
            # 1) SPACE para parar a contagem -> menu interactivo.
            qmp.sendkey("spc")
            time.sleep(0.6)
            # 2) numero da opcao.
            qmp.sendkey(args.menu_key)
            time.sleep(0.4)
            # 3) RETURN a confirmar.
            qmp.sendkey("enter")
            print("tentativa {}: spc,{},enter enviados".format(
                attempt + 1, args.menu_key), flush=True)
            time.sleep(args.round_gap)
    finally:
        qmp.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
