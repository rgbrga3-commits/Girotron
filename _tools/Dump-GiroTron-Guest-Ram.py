#!/usr/bin/env python3
"""Extrai o rasto do desktop que ficou na RAM do guest, via QMP `pmemsave`.

O `rc` redireciona o stderr do desktop para `/var/run/girotron-desktop.log`,
que vive na RAM-disk. O ciclo principal escreve ai `GT_LOOP iter=N <etapa>`
antes e depois de cada tarefa periodica, pelo que a ULTIMA linha diz em que
etapa o ciclo ficou preso. Este script despeja a memoria do guest e imprime
essas linhas (mais as mensagens `GiroTron Desktop:` e `sonda-eolite:`).

Uso:
    python3 Dump-GiroTron-Guest-Ram.py [ficheiro-de-dump] [tamanho-em-MiB]

Precisa do QEMU do ensaio a correr (monitor em /tmp/girotron-eolita-mon.sock).
"""

import json
import time
import os
import re
import socket
import sys

MONITOR = "/tmp/girotron-eolita-mon.sock"
QMP = "/tmp/girotron-eolita-qmp.sock"
DEFAULT_RAM = "/tmp/girotron-guest-ram.bin"
INTERESTING = re.compile(
    rb"(GT_LOOP[^\x00\n]{0,80}|GiroTron Desktop:[^\x00\n]{0,120}"
    rb"|sonda-eolite:[^\x00\n]{0,80})")


def monitor_command(path, text, timeout=180.0):
    """Envia um comando ao monitor HUMANO do QEMU (texto simples, sem QMP)."""
    connection = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    connection.settimeout(timeout)
    connection.connect(path)
    connection.sendall((text + "\n").encode())
    reply = b""
    while b"(qemu)" not in reply:
        chunk = connection.recv(65536)
        if not chunk:
            break
        reply += chunk
    connection.close()
    return reply.decode("latin-1", "replace")


class Qmp:
    """Ligacao minima ao QMP do QEMU (linhas JSON)."""

    def __init__(self, path, timeout=600.0):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(timeout)
        self.sock.connect(path)
        self.buffer = b""
        self.read()                             # saudacao {"QMP": {...}}
        self.command("qmp_capabilities")        # passa a modo de comandos

    def read(self):
        while b"\n" not in self.buffer:
            chunk = self.sock.recv(65536)
            if not chunk:
                break
            self.buffer += chunk
        line, _, self.buffer = self.buffer.partition(b"\n")
        if not line.strip():
            return {}
        return json.loads(line.decode("utf-8", "replace"))

    def command(self, name, **arguments):
        self.sock.sendall((json.dumps({"execute": name,
            "arguments": arguments}) + "\n").encode())
        while True:
            reply = self.read()
            if "event" in reply:                # ignora eventos assincronos
                continue
            return reply


def qmp_pmemsave(path, target, size):
    """Pede o despejo de RAM por QMP.

    O QEMU 6.2 deste ambiente NAO escreve ficheiro nenhum com o `pmemsave` do
    monitor humano (medido a 2026-12-12); o de QMP escreve. Por isso o ensaio
    (`Capture-GiroTron-FatSources.py`) abre tambem um socket QMP.
    """
    qmp = Qmp(path)
    reply = qmp.command("pmemsave", val=0, size=size, filename=target)
    qmp.sock.close()
    return reply


def main(argv):
    dump = argv[0] if len(argv) > 0 else DEFAULT_RAM
    megabytes = int(argv[1]) if len(argv) > 1 else 1024
    size = megabytes * 1024 * 1024
    if not os.path.exists(QMP):
        print("sem socket QMP em %s: o ensaio nao esta a correr" % QMP,
            file=sys.stderr)
        return 1
    print("a despejar %d MiB da RAM do guest para %s (via QMP)" % (megabytes,
        dump))
    if os.path.exists(dump):
        os.remove(dump)
    reply = qmp_pmemsave(QMP, dump, size)
    if "error" in reply:
        print("o QMP recusou o despejo: %s" % reply["error"].get("desc"),
            file=sys.stderr)
        return 1
    for _ in range(240):
        if os.path.exists(dump) and os.path.getsize(dump) == size:
            break
        time.sleep(1)
    if not os.path.exists(dump):
        print("o QEMU nao escreveu %s (despejo incompleto)" % dump,
            file=sys.stderr)
        return 1
    found = {}
    with open(dump, "rb") as handle:
        data = handle.read()
    for match in INTERESTING.finditer(data):
        text = match.group(1).decode("latin-1").strip()
        if text:
            found.setdefault(text, 0)
            found[text] += 1
    trace = [text for text in found if text.startswith("GT_LOOP")]
    print("linhas GT_LOOP distintas: %d" % len(trace))
    # O rasto tem "iter=N", pelo que ordenar por N mostra a ordem real.
    def iteration(text):
        number = re.search(r"iter=(\d+)", text)
        return int(number.group(1)) if number else -1
    for text in sorted(trace, key=iteration)[-18:]:
        print("  %s" % text)
    others = [text for text in found if not text.startswith("GT_LOOP")]
    print("mensagens do desktop (ultimas 12):")
    for text in others[-12:]:
        print("  %s" % text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))