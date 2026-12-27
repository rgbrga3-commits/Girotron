#!/usr/bin/env python3
"""helper_key -- estimula o teclado/rato do emulador (QEMU) logo no arranque.

O QEMU (usb-kbd/usb-mouse no OHCI, ou o teclado/rato PS/2) so' entrega um
relatorio ao convidado quando HÁ um evento: com a linha de interrupcao parada
(o serial mostra `USB_HID: interrupt URB failed (status=-32)` e
`OHCI: interrupt transfer failed timeout=0 halted=1`) o MINIX fica a espera
para sempre e o teclado parece morto. Este utilitario manda, durante os
primeiros segundos do arranque, teclas INOFENSIVAS (Shift sozinho, que nao
escreve nada em nenhuma consola) e um vaivem de 1 px no rato (que volta ao
mesmo sitio), para o emulador voltar a encher os endpoints de interrupcao.

Uso:
    python _tools/helper-key.py --port 5561
    python _tools/helper-key.py --port 5561 --seconds 90 --interval 1.5
    python _tools/helper-key.py --socket /tmp/el-qmp.sock
    python _tools/helper-key.py --port 5561 --keys shift,num_lock

Fala QMP (`input-send-event`), o mesmo caminho de `tmp-qmp-keys.py`, por isso
funciona com `-qmp tcp:127.0.0.1:<porta>,server=on,wait=off` ou com um socket
unix. Nao imprime nada por cada tecla (so' um ponto por volta) para nao encher
o registo do ensaio.
"""
import argparse
import json
import os
import socket
import sys
import time

# Teclas de "estimulo": nao escrevem texto nem mudam de modo.
DEFAULT_KEYS = "shift"
DEFAULT_SECONDS = 60.0
DEFAULT_INTERVAL = 1.5


def qmp_connect(args):
    if args.socket:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(20)
        sock.connect(args.socket)
    else:
        sock = socket.create_connection(("127.0.0.1", args.port), timeout=20)
    stream = sock.makefile("rwb", buffering=0)

    def readline():
        line = stream.readline()
        if not line:
            raise SystemExit("helper_key: QMP fechou a ligacao")
        return json.loads(line.decode("utf-8", "replace"))

    readline()  # saudacao
    stream.write((json.dumps({"execute": "qmp_capabilities"}) + "\n").encode())
    readline()

    def command(payload):
        stream.write((json.dumps(payload) + "\n").encode())
        while True:
            answer = readline()
            if "event" in answer:
                continue
            return answer

    return sock, command


def key_event(command, name, down):
    return command({
        "execute": "input-send-event",
        "arguments": {"events": [
            {"type": "key", "data": {"down": down,
                                     "key": {"type": "qcode", "data": name}}}
        ]},
    })


def tap_key(command, name):
    answer = key_event(command, name, True)
    if "error" in answer:
        return answer
    return key_event(command, name, False)


def wiggle_mouse(command, step):
    """Passo de 1 px na horizontal; no passo seguinte volta para o mesmo sitio."""
    return command({
        "execute": "input-send-event",
        "arguments": {"events": [
            {"type": "rel", "data": {"axis": "x", "value": step}}
        ]},
    })


def main():
    parser = argparse.ArgumentParser(
        description="Estimula o teclado/rato USB/PS2 do QEMU pelo QMP.")
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--socket", help="socket unix do QMP (ex.: /tmp/el-qmp.sock)")
    group.add_argument("--port", type=int, help="porta TCP do QMP (ex.: 5561)")
    parser.add_argument("--seconds", type=float, default=DEFAULT_SECONDS,
                        help="duracao do estimulo em segundos (omissao 60)")
    parser.add_argument("--interval", type=float, default=DEFAULT_INTERVAL,
                        help="pausa entre estimulos em segundos (omissao 1.5)")
    parser.add_argument("--keys", default=DEFAULT_KEYS,
                        help="teclas qcode separadas por virgula (omissao shift)")
    parser.add_argument("--mouse", action="store_true",
                        help="tambem faz vaivem de 1 px no rato")
    parser.add_argument("--quiet", action="store_true",
                        help="nao escreve o ponto de progresso")
    args = parser.parse_args()

    keys = [name.strip() for name in args.keys.split(",") if name.strip()]
    sock, command = qmp_connect(args)
    started = time.time()
    rounds = 0
    wiggle = 1
    try:
        while time.time() - started < args.seconds:
            for name in keys:
                answer = tap_key(command, name)
                if "error" in answer:
                    print("helper_key: tecla {} recusada: {}".format(
                        name, answer["error"]), flush=True)
            if args.mouse:
                wiggle_mouse(command, wiggle)
                wiggle = -wiggle
            rounds += 1
            if not args.quiet:
                sys.stdout.write(".")
                sys.stdout.flush()
            time.sleep(args.interval)
    except (OSError, SystemExit) as problem:
        print("\nhelper_key: fim antecipado ({})".format(problem), flush=True)
    finally:
        try:
            sock.close()
        except OSError:
            pass
    if not args.quiet:
        print("\nhelper_key: {} volta(s) de estimulo ({}) em {:.0f} s".format(
            rounds, ",".join(keys), time.time() - started), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
