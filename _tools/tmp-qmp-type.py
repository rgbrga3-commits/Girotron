#!/usr/bin/env python3
"""Escreve texto no teclado PS/2 do guest via QMP e tira screendump.

Uso: python tmp-qmp-type.py <porta> <shot.ppm> <wait1> <wait2> <linhas...>
Cada linha seguinte e' escrita seguida de RET. Linhas vazias = so RET.
"""
import json
import socket
import sys
import time

CHARMAP = {}
for ch in "abcdefghijklmnopqrstuvwxyz0123456789":
    CHARMAP[ch] = (ch,)
for ch in "ABCDEFGHIJKLMNOPQRSTUVWXYZ":
    CHARMAP[ch] = ("shift", ch.lower())
CHARMAP.update({
    "\n": ("ret",), "\r": ("ret",), " ": ("spc",),
    "/": ("slash",), "-": ("minus",), "_": ("shift", "minus"),
    ".": ("dot",), ":": ("shift", "semicolon"), ";": ("semicolon",),
    ">": ("shift", "dot"), "<": ("shift", "comma"), ",": ("comma",),
    "=": ("equal",), "+": ("shift", "equal"), "*": ("shift", "8"),
    "(": ("shift", "9"), ")": ("shift", "0"), "'": ("apostrophe",),
    '"': ("shift", "apostrophe"), "\\": ("backslash",), "|": ("shift", "backslash"),
    "$": ("shift", "4"), "%": ("shift", "5"), "!": ("shift", "1"),
    "?": ("shift", "slash"), "#": ("shift", "3"), "@": ("shift", "2"),
    "`": ("grave",), "~": ("shift", "grave"), "^": ("shift", "6"),
    "&": ("shift", "7"), "[": ("bracket_left",), "]": ("bracket_right",),
    "{": ("shift", "bracket_left"), "}": ("shift", "bracket_right"),
})


def connect(port):
    sock = socket.create_connection(("127.0.0.1", port), timeout=20)
    stream = sock.makefile("rwb", buffering=0)

    def readline():
        line = stream.readline()
        if not line:
            raise SystemExit("QMP fechou a ligacao")
        return json.loads(line.decode("utf-8", "replace"))

    def command(payload):
        stream.write((json.dumps(payload) + "\n").encode("ascii"))
        while True:
            answer = readline()
            if "event" in answer:
                continue
            return answer

    command({"execute": "qmp_capabilities"})
    return sock, command


def send_key(command, name, down):
    return command({
        "execute": "input-send-event",
        "arguments": {"events": [
            {"type": "key",
             "data": {"down": down, "key": {"type": "qcode", "data": name}}}]},
    })


def type_text(command, text, delay=0.04):
    for ch in text:
        names = CHARMAP.get(ch)
        if names is None:
            print("sem mapa para", repr(ch), flush=True)
            continue
        for name in names:
            send_key(command, name, True)
        for name in reversed(names):
            send_key(command, name, False)
        time.sleep(delay)


def main():
    port = int(sys.argv[1])
    shot = sys.argv[2]
    wait1 = float(sys.argv[3]) if len(sys.argv) > 3 else 25
    wait2 = float(sys.argv[4]) if len(sys.argv) > 4 else 60
    lines = sys.argv[5:]
    sock, command = connect(port)
    print("ligado ao QMP", port, flush=True)
    time.sleep(wait1)
    for line in lines:
        print("escreve:", repr(line), flush=True)
        type_text(command, line)
        type_text(command, "\n")
        time.sleep(1.5)
    time.sleep(wait2)
    print("screendump:", command(
        {"execute": "screendump", "arguments": {"filename": shot}}), flush=True)
    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
