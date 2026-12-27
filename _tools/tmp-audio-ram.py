#!/usr/bin/env python3
"""Le o estado do driver /service/hdaudio direto da RAM do guest.

O driver publica o veredicto em /var/run/girotron-hdaudio.status (RAM-disk):
"ativo: <ids> codec <ids> dac nid N pin nid M ..." quando o caminho de saida
ficou montado, "PARCIAL: ..." quando o codec tem converters mas o caminho
falhou, ou "ERRO: ..." nos restantes casos. Este ensaio arranca a imagem no
QEMU, despeja a RAM em fatias (QMP `pmemsave`) e imprime essas linhas -- e' a
prova do caminho do codec sem depender de keystrokes no monitor (o `sendkey`
so' chega ao guest de forma intermitente) nem de OCR.

Uso:
    python3 tmp-audio-ram.py [imagem] [MiB] [segundos-ate-ao-despejo]
"""

import json
import os
import re
import socket
import subprocess
import sys
import time
from pathlib import Path

PROJECT = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix")
DEFAULT_IMG = PROJECT / "_tools/downloads/girotron-15b-llama2-final-menu7-model.img"
QMP_PATH = "/tmp/qaudio-qmp.sock"
SERIAL = "/tmp/qaudio-ram.ser"
SLICE_MIB = 256
PATTERNS = re.compile(
    rb"(?:ativo|PARCIAL|ERRO): [^\x00\n]{0,190}"
    rb"|dac nid|pin nid|STATESTS=[0-9a-fA-F]{4}"
    rb"|sem codec a responder|nenhum controlador HDA"
    # O printf do servico vai para o LOG (nao para o console): as linhas
    # "hdaudio: ..." ficam no buffer do servico log, dentro da RAM.
    rb"|hdaudio: [^\x00\n]{0,170}"
    # O servico `pci` responde a reserva e recusa quando o ACL nao cobre o
    # dispositivo: sem estas linhas nao se sabe se a reserva foi aceite.
    rb"|pci_reserve_a:[^\x00\n]{0,120}"
    rb"|sys_privctl failed[^\x00\n]{0,80}"
    # O VM/log explicam a recusa do mapeamento (EPERM imprime "unauthorized
    # mapping"; a libsys imprime "_taskcall failed").
    rb"|unauthorized[^\x00\n]{0,100}"
    rb"|vm_map_phys:[^\x00\n]{0,80}")


class Qmp:
    def __init__(self, path, timeout=600.0):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(timeout)
        self.sock.connect(path)
        self.buffer = b""
        self.read()
        self.command("qmp_capabilities")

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
            if "event" in reply:
                continue
            return reply


def dump_and_scan(size_mib):
    """Despeja a RAM em fatias e devolve as linhas do driver distintas."""
    found = {}
    qmp = None
    for _ in range(60):
        try:
            qmp = Qmp(QMP_PATH)
            break
        except OSError:
            time.sleep(1)
    if qmp is None:
        print("sem socket QMP: o QEMU nao arrancou", file=sys.stderr)
        return found
    # Captura de ecra pelo QMP (o monitor humano nao esta a escuta): prova que
    # a interface chegou ao fim do arranque nesta mesma corrida.
    shot = "/tmp/qaudio-ram.ppm"
    if os.path.exists(shot):
        os.remove(shot)
    reply = qmp.command("screendump", filename=shot)
    print("screendump: %s" % ("ok" if "error" not in reply else reply))
    time.sleep(1)
    slice_bytes = SLICE_MIB * 1024 * 1024
    offset = 0
    while offset < size_mib * 1024 * 1024:
        target = "/tmp/qaudio-ram-slice.bin"
        if os.path.exists(target):
            os.remove(target)
        reply = qmp.command("pmemsave", val=offset, size=slice_bytes,
                            filename=target)
        if "error" in reply:
            print("pmemsave recusado: %s" % reply["error"].get("desc"),
                  file=sys.stderr)
            break
        for _ in range(120):
            if (os.path.exists(target) and
                    os.path.getsize(target) == slice_bytes):
                break
            time.sleep(1)
        if not os.path.exists(target):
            break
        with open(target, "rb") as handle:
            data = handle.read()
        os.remove(target)
        for match in PATTERNS.finditer(data):
            text = match.group(0).decode("latin-1").strip()
            # As linhas do binario sao cadeias de FORMATO ("%04x"), nao o
            # estado escrito em /var/run/girotron-hdaudio.status: o '%' separa
            # as duas.
            if not text or "%" in text:
                continue
            if text.startswith(("ativo:", "PARCIAL:", "ERRO:")) and \
                    len(text) < 24:
                continue
            found[text] = found.get(text, 0) + 1
        offset += slice_bytes
    qmp.sock.close()
    return found


def main(argv):
    image = argv[0] if len(argv) > 0 else str(DEFAULT_IMG)
    mem = int(argv[1]) if len(argv) > 1 else 1024
    seconds = int(argv[2]) if len(argv) > 2 else 120
    extra = argv[3:]
    if os.path.exists(QMP_PATH):
        os.remove(QMP_PATH)
    if os.path.exists(SERIAL):
        os.remove(SERIAL)
    command = [
        "qemu-system-i386", "-name", "GiroTronAudioRam", "-machine", "q35",
        "-m", "%dM" % mem, "-smp", "4", "-vga", "none", "-device", "ati-vga",
        "-cpu", "Opteron_G5",
        "-drive", "file=%s,format=raw,if=ide,index=0,snapshot=on" % image,
        "-boot", "order=c,menu=off", "-accel", "tcg",
        "-device", "pci-ohci,id=ohci", "-display", "none",
        "-serial", "file:%s" % SERIAL,
        "-qmp", "unix:%s,server=on,wait=off" % QMP_PATH,
        "-monitor", "none", "-no-reboot", "-no-shutdown",
    ] + extra
    print("a arrancar: %s" % image)
    print("argumentos extra: %s" % " ".join(extra))
    process = subprocess.Popen(command, stdout=subprocess.DEVNULL,
                               stderr=subprocess.STDOUT)
    print("a esperar %ds pelo arranque (interface + driver de audio)" % seconds)
    time.sleep(seconds)
    if process.poll() is not None:
        print("o QEMU terminou sozinho (rc=%s)" % process.returncode)
        return 1
    found = dump_and_scan(mem)
    try:
        process.kill()
    except OSError:
        pass
    print("== linhas do driver encontradas na RAM do guest ==")
    if not found:
        print("  (nenhuma: o driver nao escreveu o estado ou nao correu)")
        return 2
    for text in sorted(found):
        print("  %s" % text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))