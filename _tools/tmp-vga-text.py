#!/usr/bin/env python3
"""Le o texto do ecra VGA (0xB8000) de um QEMU pela ligacao QMP.

Uso: python3 tmp-vga-text.py <porta> [linhas]

Serve para ver o console do RS (mensagens "RS: service '...' exited",
panics dos servicos, etc.) que nao vao para o serial: o texto fica na
memoria de video de texto (80x25, 2 bytes por caracter).
"""
import json
import socket
import sys


def connect(port):
    sock = socket.create_connection(("127.0.0.1", port), timeout=30)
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

    def hmp(line):
        # O QMP pode devolver respostas vazias ({}) antes da resposta certa.
        for _ in range(8):
            answer = command({"execute": "human-monitor-command",
                              "arguments": {"command-line": line}})
            ret = answer.get("return")
            if isinstance(ret, str):
                return ret
        return ""

    readline()  # saudacao do QMP ({"QMP": ...}) -- sem isto as respostas
                # ficam desfasadas uma mensagem
    command({"execute": "qmp_capabilities"})
    return sock, command, hmp


def main():
    port = int(sys.argv[1])
    rows = int(sys.argv[2]) if len(sys.argv) > 2 else 25
    sock, command, hmp = connect(port)

    total = rows * 80 * 2
    raw = bytearray()
    step = 512
    off = 0
    while off < total:
        n = min(step, total - off)
        text = hmp("xp /%dxb 0x%x" % (n, 0xb8000 + off))
        for tok in text.replace("\n", " ").split():
            tok = tok.strip()
            if len(tok) >= 3 and tok.startswith("0x") and ":" in tok:
                tok = tok.split(":", 1)[1]
            if len(tok) == 2:
                try:
                    raw.append(int(tok, 16))
                except ValueError:
                    pass
        off += n
    sock.close()

    for row in range(rows):
        line = []
        for col in range(80):
            idx = (row * 80 + col) * 2
            if idx >= len(raw):
                break
            ch = raw[idx]
            line.append(chr(ch) if 32 <= ch < 127 else " ")
        text = "".join(line).rstrip()
        if text:
            print("%2d| %s" % (row, text))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
