#!/usr/bin/env python3
"""Le o ecra do Eolita com o disco PS1 (FAT32) / PS2 (NTFS) em cada ligacao.

O laboratorio do QEMU so entrega um disco ao MINIX quando ele esta numa ligacao
que um driver do GiroTron serve. Ha tres hipoteses:

  ide  -- disco de dados no IDE legacy (index=1), que o `at_wini` deveria
          servir; e o que o Test-GiroTron-Eolita-FatNtfs.py usa (no QEMU da
          ENXIO: o controlador do perfil nao e servido -- `USB-ERROS-E-
          RESOLUCOES.md` §34.4);
  ahci -- disco de dados numa porta do controlador AHCI emulado
          (`-device ich9-ahci`); ATENCAO: com essa ligacao o SeaBIOS desta
          imagem nao arranca (linha serie vazia, ecra em modo texto);
  usb  -- disco de dados como disco amovivel USB no OHCI, que e a unica
          ligacao em que o projeto tem drivers de bloco proprios (`usb_storage`
          -> `/dev/usb_disk0`); e o caso real do operador, que arranca de um
          pendrive com os ficheiros dele.

Em qualquer dos casos o guiao abre o Eolita pelo dock, percorre as unidades do
painel Goto com TAB + HOME + DOWN x N + ENTER e guarda um recorte da lista de
ficheiros e da mensagem de cada unidade. As capturas (PPM + PNG) ficam em
`test-results/<prefixo>-lista-NN.*` e a pagina inicial (linhas `EOLITA:`,
`VOLUMES:` e `SONDA`) em `<prefixo>-home-linhas.*`.

Nao faz assercoes: e ferramenta de diagnostico. O teste com assercoes e o
`Test-GiroTron-Eolita-FatNtfs.py`.

Uso:
    python3 Capture-GiroTron-FatSources.py <imagem.img> [prefixo] [--ahci|--usb]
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
OUTDIR = PROJECT / "_tools" / "test-results"
MONITOR_SOCKET = "/tmp/girotron-eolita-mon.sock"
QMP_SOCKET = "/tmp/girotron-eolita-qmp.sock"
DISK_IMAGE = "/tmp/girotron-hd-ps1ps2.img"
PREFIX = "fat"
# A RAM-disk e o ambiente de trabalho sao as duas primeiras unidades do painel
# Goto, logo as particoes do disco de dados comecam na 3.a.
FIRST_SOURCE = 2
LAST_SOURCE = 12
# > 0: em vez de percorrer unidades, fica a ler a pagina inicial (as linhas
# `SONDA`/`VOLUMES`) durante estes segundos -- e o modo que prova a descoberta
# de um pendrive que aparece depois do arranque (ver `--watch`).
WATCH_SECONDS = 0
# Caminho do despejo de RAM do guest (`--dump-ram=...`). Serve para ler o rasto
# `GT_LOOP` que o desktop deixa em /var/run/girotron-desktop.log (RAM-disk) e
# saber em que etapa do ciclo principal a interface parou.
DUMP_RAM = ""
RAM_DUMP_BYTES = 1024 * 1024 * 1024
RAM_TRACE = re.compile(
    rb"(GT_LOOP[^\x00\n]{0,80}|GiroTron Desktop:[^\x00\n]{0,120}"
    rb"|sonda-eolite:[^\x00\n]{0,80})")


class Qmp:
    """Ligacao minima ao QMP do QEMU (linhas JSON), so para o despejo de RAM.

    Medido em 2026-12-12 com o QEMU 6.2 deste ambiente: o `pmemsave` do monitor
    HUMANO nao escreve ficheiro nenhum, mas o de QMP escreve. Ver §39 de
    USB-ERROS-E-RESOLUCOES.md.
    """

    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(60)
        for _ in range(60):
            try:
                self.sock.connect(path)
                break
            except OSError:
                time.sleep(0.5)
        else:
            raise SystemExit("nao consegui ligar ao QMP do QEMU ({})".format(path))
        self.buffer = b""
        self.read()                             # saudacao {"QMP": {...}}
        self.command("qmp_capabilities")        # passa a modo de comandos

    def read(self, timeout=600.0):
        self.sock.settimeout(timeout)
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
        self.sock.sendall((json.dumps({"execute": name, "arguments": arguments})
            + "\n").encode())
        while True:
            reply = self.read()
            if "event" in reply:                # ignora eventos assincronos
                continue
            return reply


def dump_guest_ram():
    """Despeja a RAM do guest e imprime o fim do rasto do ciclo do desktop."""
    if not DUMP_RAM:
        return
    if os.path.exists(DUMP_RAM):
        os.remove(DUMP_RAM)
    print("  dump de RAM: {} ({} MiB, via QMP)".format(DUMP_RAM,
        RAM_DUMP_BYTES // (1024 * 1024)))
    qmp = Qmp(QMP_SOCKET)
    reply = qmp.command("pmemsave", val=0, size=RAM_DUMP_BYTES,
        filename=DUMP_RAM)
    if "error" in reply:
        print("  o QMP recusou o despejo: {}".format(reply["error"].get("desc")))
        return
    for _ in range(240):
        if os.path.exists(DUMP_RAM) and os.path.getsize(DUMP_RAM) == \
                RAM_DUMP_BYTES:
            break
        time.sleep(1)
    if not os.path.exists(DUMP_RAM):
        print("  o QEMU nao escreveu o despejo de RAM")
        return
    with open(DUMP_RAM, "rb") as handle:
        data = handle.read()
    seen = []
    for match in RAM_TRACE.finditer(data):
        text = match.group(1).decode("latin-1").strip()
        if text and text not in seen:
            seen.append(text)
    trace = [text for text in seen if text.startswith("GT_LOOP")]

    def iteration(text):
        number = re.search(r"iter=(\d+)", text)
        return int(number.group(1)) if number else -1

    print("  ultimas etapas do ciclo (GT_LOOP):")
    for text in sorted(trace, key=iteration)[-12:]:
        print("    {}".format(text))
    others = [text for text in seen if not text.startswith("GT_LOOP")]
    print("  mensagens do desktop:")
    for text in others[-10:]:
        print("    {}".format(text))


class Monitor:
    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        for _ in range(60):
            try:
                self.sock.connect(path)
                break
            except OSError:
                time.sleep(0.5)
        else:
            raise SystemExit("nao consegui ligar ao monitor do QEMU")
        self.read()

    def read(self, timeout=2.0):
        self.sock.settimeout(timeout)
        data = b""
        try:
            while True:
                chunk = self.sock.recv(65536)
                if not chunk:
                    break
                data += chunk
                if b"(qemu)" in data:
                    break
        except socket.timeout:
            pass
        return data.decode(errors="replace")

    def command(self, text):
        self.sock.sendall((text + "\n").encode())
        time.sleep(0.4)
        return self.read()


def read_ppm(path):
    data = Path(path).read_bytes()
    fields = []
    index = 0
    while len(fields) < 4:
        while data[index:index + 1].isspace():
            index += 1
        if data[index:index + 1] == b"#":
            while data[index:index + 1] != b"\n":
                index += 1
            continue
        start = index
        while not data[index:index + 1].isspace():
            index += 1
        fields.append(data[start:index])
    index += 1
    width, height = int(fields[1]), int(fields[2])
    return width, height, data[index:index + width * height * 3]


def crop(ppm, name, box):
    width, height, pixels = read_ppm(ppm)
    x0, y0, x1, y1 = box
    x1 = min(x1, width)
    y1 = min(y1, height)
    rows = bytearray()
    for y in range(y0, y1):
        rows += pixels[(y * width + x0) * 3:(y * width + x1) * 3]
    target = OUTDIR / "{}-{}.ppm".format(PREFIX, name)
    with open(str(target), "wb") as handle:
        handle.write("P6\n{} {}\n255\n".format(x1 - x0, y1 - y0).encode())
        handle.write(bytes(rows))
    subprocess.run(["python3", str(PROJECT / "_tools" / "PpmToPng.py"),
        str(target)], check=True)
    return target


def qemu_command(image, mode, serial):
    """Linha de comando do perfil HP EliteDesk 705 G1 (BIOS de 2014, Radeon R7).

    No modo `ahci` o disco de dados vai para a porta 0 de um controlador AHCI
    emulado e a imagem de arranque fica no IDE legacy -- e a receita que o
    `Run-GiroTron-QEMU-Image.py --ahci` usa e a unica em que o driver `ahci`
    do projeto tem um disco para publicar.
    """
    drives = [
        "-drive", "file={},format=raw,if=ide,index=0,snapshot=on".format(image),
    ]
    if mode == "ahci":
        drives += [
            "-device", "ich9-ahci,id=ahci",
            "-drive", "file={},format=raw,if=none,id=sata1".format(DISK_IMAGE),
            "-device", "ide-hd,drive=sata1,bus=ahci.0,id=ahcidata",
        ]
    elif mode == "usb" or mode == "usb2":
        # Pendrive: o disco PS1/PS2 entra como disco amovivel USB no controlador
        # OHCI (id `usbstick`), a unica ligacao em que o projeto tem drivers
        # de bloco proprios. Porta 3: as portas 1 e 2 ficam para o teclado e o
        # rato, para nao mexer na configuracao de input que ja funciona.
        #
        # Em `usb2` o pendrive vai para um SEGUNDO controlador OHCI (o HP
        # EliteDesk 705 G1 tem mais do que um): no mesmo controlador, o
        # `usb_storage` a servir o disco faz o devmand limpar e reiniciar os
        # `usb_hid` do teclado e do rato, e a entrada morre (ensaio nsC,
        # 2026-12-12: "clean begin driver=usb_hid" sem parar).
        drives += [
            "-drive",
            "file={},format=raw,if=none,id=stick,snapshot=on".format(DISK_IMAGE),
        ]
    else:
        drives += [
            "-drive", "file={},format=raw,if=ide,index=1".format(DISK_IMAGE),
        ]
    usb_devices = [
        "-device", "pci-ohci,id=ohci",
    ]
    if mode == "usb2":
        # Segundo controlador: o pendrive fica sozinho nele e o teclado e o rato
        # ficam com as transferencias de interrupcao do primeiro.
        usb_devices += [
            "-device", "pci-ohci,id=ohci2",
            "-device", "usb-storage,drive=stick,bus=ohci2.0,port=1,id=usbstick",
        ]
    elif mode == "usb":
        # O pendrive tem de ser o PRIMEIRO dispositivo USB: o resto da linha
        # (teclado e rato) entra depois. Com o disco no fim da enumeracao a
        # leitura do MBR expira e o `usb_storage` nem chega a arrancar (visto no
        # ensaio `dev1` de 2026-12-11).
        usb_devices += [
            "-device", "usb-storage,drive=stick,bus=ohci.0,port=1,id=usbstick",
        ]
    usb_devices += [
        "-device", "usb-kbd,bus=ohci.0,port=2,id=usbkbd",
        "-device", "usb-mouse,bus=ohci.0,port=3,id=usbmouse",
    ]
    return [
        "qemu-system-i386",
        "-name", "Computador: HP EliteDesk 705 G1,, BIOS de 2014 e Radeon R7",
        "-machine", "q35",
    ] + drives + [
        "-device", "intel-hda",
        "-device", "hda-duplex",
        "-rtc", "base=localtime",
        "-m", "1024M", "-smp", "4",
        "-vga", "none", "-device", "ati-vga",
        "-boot", "order=c,menu=off",
        "-accel", "tcg,thread=multi",
        "-cpu", "Opteron_G5",
    ] + usb_devices + [
        "-display", "none",
        "-serial", "file:{}".format(serial),
        "-monitor", "unix:{},server,nowait".format(MONITOR_SOCKET),
        "-qmp", "unix:{},server,nowait".format(QMP_SOCKET),
        "-no-reboot",
    ]


def main(argv):
    global PREFIX, FIRST_SOURCE, LAST_SOURCE, WATCH_SECONDS, DUMP_RAM

    args = [item for item in argv[1:] if not item.startswith("--")]
    for item in argv[1:]:
        if item.startswith("--first="):
            FIRST_SOURCE = int(item.split("=", 1)[1])
        elif item.startswith("--last="):
            LAST_SOURCE = int(item.split("=", 1)[1])
        elif item.startswith("--watch="):
            WATCH_SECONDS = int(item.split("=", 1)[1])
        elif item.startswith("--dump-ram="):
            DUMP_RAM = item.split("=", 1)[1]
    if "--ahci" in argv:
        mode = "ahci"
    elif "--usb2" in argv:
        mode = "usb2"
    elif "--usb" in argv:
        mode = "usb"
    else:
        mode = "ide"
    image = args[0] if args else "/tmp/girotron-15b-ahci-amd.img"
    if len(args) > 1:
        PREFIX = args[1]
    serial = OUTDIR / (PREFIX + ".serial.log")
    OUTDIR.mkdir(parents=True, exist_ok=True)
    if os.path.exists(MONITOR_SOCKET):
        os.unlink(MONITOR_SOCKET)
    if not os.path.exists(DISK_IMAGE):
        raise SystemExit("falta o disco de teste: corre Make-GiroTron-Data-Disks.sh")

    qemu = qemu_command(image, mode, serial)
    print("a arrancar o QEMU (disco PS1/PS2 no {}), imagem {}".format(
        mode.upper(), Path(image).name))
    err = open(str(OUTDIR / (PREFIX + ".qemu.err")), "w")
    process = subprocess.Popen(qemu, stdout=subprocess.DEVNULL, stderr=err)
    time.sleep(5)
    if process.poll() is not None:
        err.close()
        raise SystemExit("o QEMU saiu logo no arranque: ver {}.qemu.err".format(
            PREFIX))
    monitor = None
    try:
        monitor = Monitor(MONITOR_SOCKET)
        deadline = time.time() + 420
        while time.time() < deadline:
            text = serial.read_text(errors="replace") if serial.exists() else ""
            if "som de abertura" in text:
                break
            time.sleep(3)
        print("desktop arrancado; a esperar a sonda (+40 s)...")
        time.sleep(40)

        def shot(name):
            target = OUTDIR / "{}-{}.ppm".format(PREFIX, name)
            monitor.command("screendump {}".format(target))
            time.sleep(1.2)
            monitor.command("screendump {}".format(target))
            time.sleep(1.0)
            subprocess.run(["python3", str(PROJECT / "_tools" / "PpmToPng.py"),
                str(target)], check=True)
            return target

        def key(name, delay=0.8):
            monitor.command("sendkey {}".format(name))
            time.sleep(delay)

        # Posicao do ponteiro do rato (o `mouse_move` do monitor e relativo).
        cursor = [512, 384]

        def click(x, y):
            """Clique do rato no ecra (move + botao 1)."""
            monitor.command("mouse_move {} {}".format(x - cursor[0],
                y - cursor[1]))
            cursor[0], cursor[1] = x, y
            time.sleep(0.4)
            monitor.command("mouse_button 1")
            time.sleep(0.3)
            monitor.command("mouse_button 0")
            time.sleep(0.8)

        def jump_to(index):
            """Escolhe a fonte `index` do painel Goto e monta-a com ENTER.

            O foco do painel era o que tornava este passo incerto: o TAB troca
            entre a lista e as unidades, portanto o estado inicial decidia se as
            setas mexiam nas fontes ou nos ficheiros. Aqui comeca-se por um
            clique numa linha do painel (o clique fixa o foco nas unidades, ver
            `eolite_click` do desktop) e so depois se usa HOME + setas.
            """
            click(150, 242)          # 6.a linha visivel: RAM-disk + ambiente + 4 HD
            key("home", 0.5)
            for _ in range(index):
                key("down", 0.35)
            key("ret", 0.8)
            time.sleep(3.0)

        home = shot("p1-home")
        crop(home, "home-linhas", (100, 455, 940, 585))

        if WATCH_SECONDS > 0:
            """
            Modo de espera: o `usb_storage` e os discos ATA/AHCI podem aparecer
            depois de o Eolita abrir, e a sonda volta a medir de 30 em 30 s (e
            volta a varrer /dev antes de medir). Aqui so se le a pagina inicial:
            e o que prova que a unidade nova entra no Goto e que o FAT monta.
            O rato e mexido entre capturas para o protetor de ecra nao tapar o
            ecra.
            """
            rounds = int(WATCH_SECONDS / 25) + 1
            for round_index in range(rounds):
                monitor.command("mouse_move 3 0")
                monitor.command("mouse_move -3 0")
                time.sleep(25)
                view = shot("p3-sonda-{:02d}".format(round_index))
                crop(view, "sonda-{:02d}".format(round_index),
                    (100, 455, 940, 585))
                print("  sonda {:>2}: capturada".format(round_index))
            dump_guest_ram()
            monitor.command("quit")
            print("capturas em {} (prefixo {})".format(OUTDIR, PREFIX))
            return 0

        # Abre o Eolita pelo dock: TAB (foco na 1a letra) + RIGHT (letra E) +
        # ENTER.
        key("tab", 1.5)
        key("right", 1.5)
        key("ret", 4.0)
        eolita = shot("p2-eolita")
        crop(eolita, "goto-0", (100, 110, 300, 350))

        for index in range(FIRST_SOURCE, LAST_SOURCE + 1):
            jump_to(index)
            full = shot("fonte-{:02d}".format(index))
            # A mensagem da unidade (sucesso ou erro) sai na lista, porque a
            # linha de estado da janela encosta ao fundo do ecra.
            crop(full, "lista-{:02d}".format(index), (130, 250, 900, 340))
            crop(full, "estado-{:02d}".format(index), (108, 600, 930, 686))
            print("  fonte {:>2}: capturada".format(index))
        monitor.command("quit")
    finally:
        err.close()
        time.sleep(2)
        if process.poll() is None:
            process.kill()
    print("capturas em {} (prefixo {})".format(OUTDIR, PREFIX))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
