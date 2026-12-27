#!/usr/bin/env python3
"""Boot a GiroTron image in a local QEMU and capture evidence.

The image is always opened read-only for the guest (snapshot=on), so the file
on disk is never modified. Serial output and a screenshot are written next to
the requested prefix, together with the exact QEMU command line.

Example:
    python _tools/Run-GiroTron-QEMU-Image.py \
        --image _tools/downloads/girotron-15b-xhci-hid-phase1-client-queue-20261122.img \
        --prefix _tools/test-results/girotron-local-run-20261120

and, to exercise the UHCI HCD instead of the default OHCI, with the pendrive on
the UHCI bus and a QMP port pinned for reproducibility (the image is always a
15b build):

    python _tools/Run-GiroTron-QEMU-Image.py \
        --image _tools/downloads/girotron-15b-usb-drivers-20261122.img \
        --prefix _tools/test-results/girotron-15b-usb-drivers-20261122 \
        --usb-controller uhci --usb-hid none \
        --usb-storage _tools/test-results/girotron-usb-hdc-log-stick.img \
        --qmp-port 45771 --max-seconds 600 --post-desktop-seconds 200
"""

import argparse
import json
import os
import socket
import struct
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_QEMU = r"C:\Program Files\qemu\qemu-system-i386.exe"
QEMU_TARGET_LABEL = (
    "Computador: HP EliteDesk 705 G1 - BIOS 2014 - Radeon R7"
)
QEMU_DEFAULT_CPU_MODEL = "Opteron_G5"
QEMU_DEFAULT_CPUS = 4
QEMU_DEFAULT_MACHINE = "q35"
QEMU_DEFAULT_VGA = "ati"
QEMU_DEFAULT_USB_CONTROLLER = "ohci"
QEMU_VGA_MODELS = ("ati", "std")
VISIBLE_BOOT_HOLD_SECONDS = 60
VISIBLE_SCREEN_SAMPLE_SECONDS = 5

# The default OHCI profile matches the full/low-speed USB HID devices used by
# this keyboard/mouse test. QEMU's xHCI was unavailable to the guest in the
# last visible run, so selecting it by default only exercised the safe fallback.
# The controller id also names its USB bus ("<id>.0"), where devices attach.
# EHCI cannot host full-speed devices, so --usb-controller ehci should also use
# --usb-hid none (the pendrive enumerates at high speed).
USB_CONTROLLERS = {
    "xhci": {"device": "qemu-xhci,id=xhci,p2=4,p3=0", "bus": "xhci.0",
             "ports": 4},
    "ehci": {"device": "usb-ehci,id=ehci", "bus": "ehci.0", "ports": 6},
    "uhci": {"device": "piix3-usb-uhci,id=uhci", "bus": "uhci.0",
             "ports": 2},
    "ohci": {"device": "pci-ohci,id=ohci", "bus": "ohci.0", "ports": 3},
}
# Numeric selection keys in the canonical GiroTron BOOT.CFG HCD menu.
BOOT_MENU_HCD_KEYS = {"uhci": 3, "ohci": 4, "ehci": 5, "xhci": 6}


def free_port():
    """Return a currently free TCP port for the QMP monitor."""
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def kvm_supported(qemu_binary):
    """True se este binario QEMU anuncia o acelerador kvm.

    O QEMU do Windows (build actual) so traz `tcg`; `-accel kvm` aborta com
    "invalid accelerator kvm". Sem KVM o `xsetbv` (AVX) nao executa e o kernel
    trava em fpu_init(), por isso o runner pede kvm por omissao mas recua para
    tcg quando o binario nao o suporta.
    """
    try:
        result = subprocess.run([qemu_binary, "-accel", "help"],
                                capture_output=True, text=True, timeout=20)
    except (OSError, subprocess.SubprocessError):
        return False
    return "kvm" in ((result.stdout or "") + (result.stderr or ""))


def desktop_is_ready(serial_text):
    return any(marker in serial_text for marker in DESKTOP_READY_MARKERS)


def ppm_visibility_metrics(ppm_data):
    """Measure sampled colors in a binary PPM without external imaging libs."""
    if not ppm_data.startswith(b"P6"):
        return None

    index = 0
    tokens = []
    while len(tokens) < 4:
        while index < len(ppm_data):
            if ppm_data[index] in b" \t\r\n\v\f":
                index += 1
            elif ppm_data[index] == ord("#"):
                newline = ppm_data.find(b"\n", index)
                if newline < 0:
                    return None
                index = newline + 1
            else:
                break
        start = index
        while (index < len(ppm_data) and
               ppm_data[index] not in b" \t\r\n\v\f#"):
            index += 1
        if start == index:
            return None
        tokens.append(ppm_data[start:index])

    if tokens[0] != b"P6":
        return None
    try:
        width, height, max_value = (int(token) for token in tokens[1:])
    except ValueError:
        return None
    if width <= 0 or height <= 0 or max_value != 255:
        return None

    if index >= len(ppm_data) or ppm_data[index] not in b" \t\r\n\v\f":
        return None
    if ppm_data[index:index + 2] == b"\r\n":
        index += 2
    else:
        index += 1
    pixel_count = width * height
    payload_size = pixel_count * 3
    if len(ppm_data) - index < payload_size:
        return None

    sample_step = max(1, (pixel_count + 19999) // 20000)
    sample_count = 0
    nonblack_count = 0
    blue_count = 0
    light_count = 0
    colors = set()
    for pixel_index in range(0, pixel_count, sample_step):
        offset = index + pixel_index * 3
        red, green, blue = ppm_data[offset:offset + 3]
        color = (red, green, blue)
        if len(colors) < 512:
            colors.add(color)
        sample_count += 1
        if max(color) > 16:
            nonblack_count += 1
        if blue > 180 and blue > red * 1.08 and blue > green * 1.01:
            blue_count += 1
        if min(color) > 180:
            light_count += 1

    return {
        "nonblack_ratio": nonblack_count / sample_count,
        "blue_ratio": blue_count / sample_count,
        "light_ratio": light_count / sample_count,
        "distinct_colors": len(colors),
        "sample_count": sample_count,
    }


def ppm_is_girotron_desktop(ppm_data):
    """Recognize the blue-and-light desktop, rejecting black/boot screens."""
    metrics = ppm_visibility_metrics(ppm_data)
    return bool(
        metrics and metrics["nonblack_ratio"] >= 0.80 and
        metrics["blue_ratio"] >= 0.10 and
        metrics["light_ratio"] >= 0.60 and
        metrics["distinct_colors"] >= 16)


# Recorte do relogio da barra de tarefas (ver _tools/Check-GiroTron-Taskbar-Clock.py):
# o Eolita desenha "DD-MM-AAAA HH:MM:SS" em (14,10), texto claro sobre fundo escuro.
CLOCK_CROP_X0, CLOCK_CROP_X1 = 10, 190
CLOCK_CROP_Y0, CLOCK_CROP_Y1 = 6, 22
CLOCK_BRIGHT = 120


def ppm_parse(ppm_data):
    """Parse a binary P6 PPM; return (width, height, payload) or None."""
    if not isinstance(ppm_data, (bytes, bytearray)):
        return None
    if not ppm_data.startswith(b"P6"):
        return None
    index = 0
    tokens = []
    while len(tokens) < 4:
        while index < len(ppm_data) and ppm_data[index:index + 1].isspace():
            index += 1
        if ppm_data[index:index + 1] == b"#":
            newline = ppm_data.find(b"\n", index)
            if newline < 0:
                return None
            index = newline + 1
            continue
        start = index
        while index < len(ppm_data) and not ppm_data[index:index + 1].isspace():
            index += 1
        if start == index:
            return None
        tokens.append(ppm_data[start:index])
    try:
        width, height, max_value = (int(token) for token in tokens[1:4])
    except ValueError:
        return None
    if width <= 0 or height <= 0 or max_value != 255:
        return None
    if index >= len(ppm_data) or ppm_data[index:index + 1] not in b" \t\r\n\v\f":
        return None
    if ppm_data[index:index + 2] == b"\r\n":
        index += 2
    else:
        index += 1
    payload = ppm_data[index:]
    if len(payload) < width * height * 3:
        return None
    return width, height, payload


def ppm_is_dark(ppm_data):
    """True when the frame is essentially black (dark VBE / no progress)."""
    metrics = ppm_visibility_metrics(ppm_data)
    if not metrics:
        return False
    return metrics["nonblack_ratio"] < 0.02


def ppm_clock_signature(ppm_data):
    """Signature of the taskbar-clock text, to detect a frozen clock."""
    parsed = ppm_parse(ppm_data)
    if not parsed:
        return None
    width, height, payload = parsed
    x1 = min(CLOCK_CROP_X1, width)
    y1 = min(CLOCK_CROP_Y1, height)
    if x1 <= CLOCK_CROP_X0 or y1 <= CLOCK_CROP_Y0:
        return None
    bits = bytearray()
    for y in range(CLOCK_CROP_Y0, y1):
        row = y * width
        for x in range(CLOCK_CROP_X0, x1):
            offset = (row + x) * 3
            if max(payload[offset], payload[offset + 1],
                   payload[offset + 2]) >= CLOCK_BRIGHT:
                bits.append(1)
            else:
                bits.append(0)
    return bytes(bits)


def vbe_handoff_waiting_for_first_frame(serial_text):
    return ("GiroTron: VBE em accao" in serial_text and
            not desktop_is_ready(serial_text))


# Markers printed by the boot, first-frame handoff, tests, and USB stack.
DESKTOP_READY_MARKERS = (
    "GiroTron Desktop: pronto em",
    "GiroTron Desktop ativo em",
    "GiroTron: first framebuffer frame; starting input",
    "SYS_AI_KERNEL_TEST: starting after first framebuffer frame",
)
INTERNAL_FAILURE_MARKERS = (
    "SYS_AI_KERNEL_TEST: FAIL",
    "SYS_AI AVX_CONTEXT_TEST: FAIL",
    "GiroTron: PCI unavailable before framebuffer",
    "GiroTron: framebuffer service failed",
    "GiroTron: desktop grafico terminou com erro",
    "GiroTron: command timed out after",
    "success=false",
    "sucesso=false",
)
BOOT_MARKERS = [
    "GiroTron: rc.local started",
    "GiroTron: framebuffer service active",
    "GiroTron: launching desktop",
    *DESKTOP_READY_MARKERS,
    "SYS_AI_KERNEL_TEST: PASS",
    "SYS_AI_KERNEL_TEST: FAIL",
]
USB_MARKERS = [
    "USBD: Starting USBD",
    "USBD: xHCI: controller started",
    "USB_DEVICE_CONNECT",
    "USB_REGISTER_DRIVER",
    "USBD-DISPATCH",
    "USB_HID-TRACE",
    "RAW_OPEN_OK",
    "BOOTLOG: WRITE_OK",
]
# Evidence of the USB-backed HDC / boot-log write on the pendrive.
PENDRIVE_MARKERS = [
    "usb_disk",
    "RAW_OPEN_OK",
    "BOOTLOG: WRITE_OK",
    "boot log read-back verified",
    "USB_TEST: READ_WRITE_OK",
    "FORMAT_BEGIN",
]
INPUT_MARKERS = [
    "GIROTRON_INPUT_SOURCES",
    "recebeu evento",
]
# State of the post-boot USB stack in the boot script, useful to explain a run
# where no device is ever dispatched.
USB_STATE_MARKERS = [
    "GiroTron: ensuring USB device manager is available",
    "GiroTron: USB host desativado",
    "GiroTron: USB device manager and PCI active",
    "starting USB host controller",
]
# Host-controller bring-up and the post-boot disk scan. The first lines come
# from the i386 HCDs (printed on the console; they only reach the serial log
# when the service output is redirected), the rest from the boot script, and
# they are what makes a run on a controller other than xHCI readable.
USB_CONTROLLER_MARKERS = [
    "UHCI: controller ready",
    "UHCI: no PCI class 0x0c0300 controller found",
    "EHCI: controller ready",
    "EHCI: no PCI class 0x0c0320 controller found",
    "USBD: no supported USB host controller found",
    "GiroTron: USB experimental selecionado no boot",
    "GiroTron: USB device manager and PCI active",
    "GiroTron: starting USB host controller",
    "GiroTron: USB host startup requested",
    "GiroTron: scanning USB disks for HDC partition",
    "GiroTron: USB HDC disk scan wait=",
    "USB_TEST: READ_WRITE_OK",
]
# Lines that report how many USB disks the boot script found, so a results file
# answers "did the pendrive appear?" without opening the serial log.
USB_SCAN_MARKERS = [
    "USB HDC disk scan",
    "USB_TEST: ",
    "usb_disk",
    "RAW_OPEN_OK",
]
# Estado do armazenamento numa corrida SATA/AHCI: o rc diz se o driver arrancou
# ou se foi desligado por sysenv, e o proprio driver imprime as unidades que
# publicou. Sem estes marcadores, uma corrida com --ahci obrigaria a abrir o log
# serie a mao para responder a "o AHCI entrou no arranque?".
STORAGE_MARKERS = [
    "GiroTron: iniciando ahci",
    "GiroTron: ahci ativo (SATA)",
    "GiroTron: ahci indisponivel",
    "GiroTron: ahci desligado por sysenv",
    "AHCI0: HBA v",
    "ahci: desligado por sysenv",
]
# Cancelamento de URB no usbd quando um dispositivo desaparece: prova que a fila
# por pipe foi esvaziada com ENODEV em vez de deixar o cliente bloqueado.
USB_CANCEL_MARKERS = [
    "URB cancel:",
    "URB watchdog:",
    "xHCI: port status change with device detached",
]


class QmpError(RuntimeError):
    pass


class Qmp:
    """Minimal QEMU Machine Protocol client (greeting, commands, events).

    Reads through recv() with an explicit buffer: a socket timeout must not
    poison the stream, because the guest can briefly starve QEMU's main loop
    while the desktop polls the input devices.
    """

    def __init__(self, host, port, connect_timeout=60.0, command_timeout=20.0):
        deadline = time.time() + connect_timeout
        while True:
            try:
                self.sock = socket.create_connection((host, port), timeout=5.0)
                break
            except OSError:
                if time.time() > deadline:
                    raise
                time.sleep(0.2)
        self.sock.settimeout(command_timeout)
        self.buffer = b""
        self._read_greeting()
        self.execute("qmp_capabilities")

    def set_timeout(self, seconds):
        self.sock.settimeout(seconds)

    def _read_message(self):
        while b"\n" not in self.buffer:
            try:
                chunk = self.sock.recv(4096)
            except socket.timeout:
                raise QmpError("QMP command timed out")
            if not chunk:
                raise QmpError("QMP connection closed")
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b"\n", 1)
        return json.loads(line.decode("utf-8", "replace"))

    def _read_greeting(self):
        while True:
            message = self._read_message()
            if "QMP" in message:
                return

    def execute(self, command, **arguments):
        payload = {"execute": command}
        if arguments:
            payload["arguments"] = arguments
        self.sock.sendall((json.dumps(payload) + "\n").encode())
        while True:
            message = self._read_message()
            if "return" in message or "error" in message:
                return message

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


def query_qemu_status(qmp):
    response = qmp.execute("query-status")
    if "error" in response:
        raise QmpError("QMP query-status failed: {}".format(response["error"]))
    status = response.get("return")
    if not isinstance(status, dict) or not isinstance(
            status.get("running"), bool):
        raise QmpError("QMP query-status returned an invalid state")
    return status


def qemu_status_is_stopped(status):
    return status.get("running") is not True


def wait_for_input_services(qmp, seconds):
    deadline = time.time() + seconds
    while time.time() < deadline:
        status = query_qemu_status(qmp)
        if qemu_status_is_stopped(status):
            raise QmpError("QEMU stopped while waiting for input services")
        time.sleep(min(2.0, deadline - time.time()))


class VncClient:
    """Minimal RFB client for sending real keyboard and pointer events."""

    def __init__(self, host, port, timeout=20.0):
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.sock.settimeout(timeout)
        try:
            self._handshake()
        except Exception:
            self.close()
            raise

    def _read_exact(self, size):
        data = bytearray()
        while len(data) < size:
            chunk = self.sock.recv(size - len(data))
            if not chunk:
                raise QmpError("VNC connection closed during handshake")
            data.extend(chunk)
        return bytes(data)

    def _handshake(self):
        version = self._read_exact(12)
        if not version.startswith(b"RFB 003."):
            raise QmpError("unsupported VNC protocol version: {!r}".format(
                version))
        server_minor = int(version[8:11])
        client_minor = min(server_minor, 8)
        if client_minor < 7:
            raise QmpError("VNC server protocol 3.7 or newer is required")
        self.sock.sendall("RFB 003.{:03d}\n".format(
            client_minor).encode("ascii"))

        security_count = self._read_exact(1)[0]
        if security_count == 0:
            reason_size = struct.unpack(">I", self._read_exact(4))[0]
            reason = self._read_exact(reason_size).decode(
                "utf-8", "replace")
            raise QmpError("VNC server rejected connection: {}".format(
                reason))
        security_types = self._read_exact(security_count)
        if 1 not in security_types:
            raise QmpError("VNC server does not offer unauthenticated access")
        self.sock.sendall(b"\x01")
        result = struct.unpack(">I", self._read_exact(4))[0]
        if result != 0:
            raise QmpError("VNC security negotiation failed")

        self.sock.sendall(b"\x01")
        server_init = self._read_exact(24)
        self.width, self.height = struct.unpack(">HH", server_init[:4])
        name_size = struct.unpack(">I", server_init[20:24])[0]
        self._read_exact(name_size)
        if self.width == 0 or self.height == 0:
            raise QmpError("VNC server returned an empty framebuffer")

    def send_key(self, keysym, down):
        self.sock.sendall(struct.pack(">BB2xI", 4, int(down), keysym))

    def send_pointer(self, x, y, buttons=0):
        self.sock.sendall(struct.pack(">BBHH", 5, buttons, x, y))

    def input_rounds(self, rounds, delay=1.0):
        sent = 0
        for index in range(rounds):
            x = min(self.width - 1, 100 + index * 7)
            y = min(self.height - 1, 100 + index * 5)
            self.send_key(0x61, True)
            time.sleep(0.1)
            self.send_key(0x61, False)
            self.send_pointer(x, y)
            self.send_pointer(x, y, 1)
            time.sleep(0.1)
            self.send_pointer(x, y)
            sent += 1
            time.sleep(delay)
        return sent

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


def build_qemu_args(config):
    controller = USB_CONTROLLERS[
        config.get("usb_controller", QEMU_DEFAULT_USB_CONTROLLER)]
    bus = controller["bus"]
    machine = config.get("machine_model", QEMU_DEFAULT_MACHINE)
    machine += ",i8042={}".format(
        "on" if ps2_controller_enabled(config) else "off")
    vga_model = config.get("vga_model", QEMU_DEFAULT_VGA)
    args = [
        config["qemu"],
        "-name", config["title"],
        "-machine", machine,
        "-rtc", "base={}".format(config.get("rtc_base", "localtime")),
        "-m", "{}M".format(config["memory_mib"]),
        "-smp", str(config["cpus"]),
    ]
    if vga_model == "ati":
        args += ["-vga", "none", "-device", "ati-vga"]
    elif vga_model == "std":
        args += ["-vga", "std"]
    else:
        raise ValueError("unsupported VGA model: {}".format(vga_model))
    args += [
        "-drive", "file={},format=raw,if=ide,index=0,snapshot=on".format(
            config["image"]),
        "-boot", "order=c,menu=off",
        "-accel", config["accel"],
        "-device", controller["device"],
    ]
    if config.get("cpu_model"):
        args += ["-cpu", config["cpu_model"]]
    if config["data_image"]:
        if config.get("ahci"):
            # O disco de dados passa a ser um dispositivo SATA no controlador
            # AHCI emulado (ich9-ahci) e a porta 0 do controlador. A imagem de
            # arranque fica no IDE de proposito: uma regressao no AHCI nunca
            # pode impedir o arranque, que e justamente o que se quer validar
            # por cima de um boot saudavel.
            args += [
                "-device", "ich9-ahci,id=ahci",
                "-drive",
                "file={},format=raw,if=none,id=sata0,snapshot=on".format(
                    config["data_image"]),
                "-device", "ide-hd,drive=sata0,bus=ahci.0,id=ahcidata",
            ]
        else:
            args += ["-drive",
                     "file={},format=raw,if=ide,index=1,snapshot=on".format(
                         config["data_image"])]
    # Device order matters: the pendrive must be the first attached device (its
    # MBR reads time out when it is attached after the HID devices), so the
    # stick takes port 1 and the keyboard/mouse follow. This counter is the USB
    # port number and is deliberately unrelated to the QMP port below.
    attached = 0
    usb_port = 1
    if config["usb_storage"]:
        stick_options = "if=none,id=stick,format=raw,file={}".format(
            config["usb_storage"])
        if not config.get("usb_writable"):
            stick_options += ",snapshot=on"
        args += [
            "-drive", stick_options,
            "-device",
            "usb-storage,drive=stick,bus={},port={},id=usbstick".format(
                bus, usb_port),
        ]
        attached += 1
        usb_port += 1
    if config["usb_hid"] in ("both", "kbd"):
        args += ["-device",
                 "usb-kbd,bus={},port={},id=usbkbd".format(bus, usb_port)]
        attached += 1
        usb_port += 1
    if config["usb_hid"] in ("both", "mouse"):
        args += ["-device",
                 "usb-mouse,bus={},port={},id=usbmouse".format(bus, usb_port)]
        attached += 1
        usb_port += 1
    # NIC opcional (--net-model). Sem placa emulada o netinit so pode concluir
    # "SEM-DRIVER": o teste da rede exige hardware presente no QEMU.
    net_model = config.get("net_model", "none")
    if net_model not in ("none", None, ""):
        args += [
            "-netdev", "user,id=net0",
            "-device", "{},netdev=net0".format(net_model),
        ]
    if attached > controller["ports"]:
        raise ValueError(
            "{} USB device(s) requested but the {} controller only has {} "
            "port(s); use --usb-hid to attach fewer devices".format(
                attached, config.get(
                    "usb_controller", QEMU_DEFAULT_USB_CONTROLLER),
                controller["ports"]))
    if config.get("display") == "sdl":
        args += ["-display", "sdl"]
    else:
        args += ["-display", "none"]
    if config["vnc"] is not None:
        vnc_port = config["vnc"]
        if not 5900 <= vnc_port <= 5999:
            raise ValueError("VNC TCP port must be between 5900 and 5999")
        args += ["-vnc", "127.0.0.1:{}".format(vnc_port - 5900)]
    args += [
        "-serial", "file:{}".format(config["serial_log"]),
        "-monitor", "none",
        # The QMP port must be the one the client opens, so it comes straight
        # from the config: reusing the USB port counter here made QEMU listen on
        # the number of attached devices and every run died with a refused
        # connection unless the OS happened to hand out the same port.
        "-qmp", "tcp:127.0.0.1:{},server=on,wait=off".format(
            config["qmp_port"]),
        "-S",
        "-no-reboot",
        "-no-shutdown",
    ]
    if config.get("debugcon_log"):
        args += [
            "-debugcon", "file:{}".format(config["debugcon_log"]),
            "-global", "isa-debugcon.iobase=0xe9",
        ]
    if config.get("qemu_trace_log"):
        args += [
            "-d", "int,cpu_reset,guest_errors",
            "-D", config["qemu_trace_log"],
        ]
    return args


def ps2_controller_enabled(config):
    return bool(config.get("ps2"))


def running_qemu_count():
    """Count running qemu-system-i386 processes (a duplicate run would make
    the guest starve QEMU's main loop and break the QMP monitor)."""
    try:
        result = subprocess.run(
            ["tasklist", "/FI", "IMAGENAME eq qemu-system-i386.exe", "/NH"],
            capture_output=True, text=True, timeout=15)
    except (OSError, subprocess.SubprocessError):
        return 0
    return sum(1 for line in result.stdout.splitlines()
               if "qemu-system-i386.exe" in line)


def convert_to_png(ppm_path):
    """Write a PNG next to the PPM so the screenshot is easy to open."""
    try:
        from PIL import Image
    except ImportError:
        return None
    png_path = ppm_path.with_suffix(".png")
    with Image.open(str(ppm_path)) as image:
        image.save(str(png_path))
    return png_path


def read_text(path):
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as handle:
            return handle.read()
    except OSError:
        return ""


def first_line_numbers(text, markers):
    found = {}
    lines = text.splitlines()
    for marker in markers:
        for number, line in enumerate(lines, start=1):
            if marker in line:
                found[marker] = number
                break
    return found


def send_events(qmp, events, device=None):
    arguments = {"events": events}
    if device:
        arguments["device"] = device
    return qmp.execute("input-send-event", **arguments)


def input_rounds(qmp, rounds, delay, key_device=None, mouse_device=None):
    """Inject keyboard and mouse events.

    Explicit QMP device ids route events directly to the selected USB HID
    devices. Hold each key/button briefly so the guest's HID polling interval
    can observe the pressed state.
    """
    sent = 0
    for _index in range(rounds):
        keys = send_events(qmp, [
            {"type": "key", "data": {"down": True,
                                     "key": {"type": "qcode", "data": "a"}}},
        ], key_device)
        time.sleep(0.1)
        key_release = send_events(qmp, [
            {"type": "key", "data": {"down": False,
                                     "key": {"type": "qcode", "data": "a"}}},
        ], key_device)
        mouse_results = []
        if mouse_device or key_device is None:
            mouse_results.append(send_events(qmp, [
                {"type": "rel", "data": {"axis": "x", "value": 6}},
                {"type": "rel", "data": {"axis": "y", "value": 4}},
            ], mouse_device))
            mouse_results.append(send_events(qmp, [
                {"type": "btn", "data": {"down": True, "button": "left"}},
            ], mouse_device))
            time.sleep(0.1)
            mouse_results.append(send_events(qmp, [
                {"type": "btn", "data": {"down": False, "button": "left"}},
            ], mouse_device))
        if ("error" not in keys and "error" not in key_release and
                all("error" not in result for result in mouse_results)):
            sent += 1
        time.sleep(delay)
    return sent


def send_keys(qmp, sequence, delay=0.8, hold_ms=150, shots=False,
              shot_prefix=""):
    """Send an HMP sendkey sequence such as "tab,right,sleep:2,enter".

    A hold time makes the press last long enough for the MINIX input server to
    deliver it (the plain 100 ms default was lost with the USB keyboard), and
    "sleep:NN" steps let the guest repaint between GUI actions. With shots=True
    one screenshot is written after every step.
    """
    sent = []
    shot_index = 0
    for step in sequence.split(","):
        step = step.strip()
        if not step:
            continue
        if step.startswith("sleep:"):
            try:
                time.sleep(float(step.split(":", 1)[1]))
            except ValueError:
                pass
        else:
            command = "sendkey " + step
            if hold_ms:
                command += " {}".format(int(hold_ms))
            try:
                hmp(qmp, command)
                sent.append(step)
            except (QmpError, OSError) as problem:
                print("sendkey {} failed: {}".format(step, problem), flush=True)
                break
            time.sleep(delay)
        if shots and shot_prefix:
            shot_index += 1
            shot_path = "{}.step{:02d}.ppm".format(shot_prefix, shot_index)
            try:
                hmp(qmp, "screendump " + shot_path)
            except (QmpError, OSError):
                pass
    return sent


def send_boot_menu_keys(qmp, sequence, startup_delay, key_delay):
    """Choose a MINIX boot-monitor entry before its configured timeout."""
    if startup_delay < 0:
        raise ValueError("boot-menu startup delay must be non-negative")
    time.sleep(startup_delay)
    expected = [
        step.strip() for step in sequence.split(",")
        if step.strip() and not step.strip().startswith("sleep:")
    ]
    sent = send_keys(qmp, sequence, delay=key_delay)
    if sent != expected:
        raise QmpError("sent {} of {} requested boot-menu keys".format(
            len(sent), len(expected)))
    return sent


def split_input_device(value):
    """Parse "KEY" or "KEY:MOUSE" into the two device ids."""
    if not value:
        return None, None
    if ":" in value:
        key, mouse = value.split(":", 1)
        return key or None, mouse or None
    return value, None


def hmp(qmp, command_line):
    """Run a human-monitor-command and return its textual output."""
    answer = qmp.execute("human-monitor-command",
                         **{"command-line": command_line})
    if "error" in answer:
        raise QmpError(str(answer["error"]))
    return answer.get("return", "") or ""


def capture_framebuffer_ppm(qmp, screenshot_path):
    """Capture a fresh framebuffer image, never reusing an earlier sample."""
    try:
        screenshot_path.unlink()
    except FileNotFoundError:
        pass
    hmp(qmp, "screendump " + str(screenshot_path.resolve()))
    return screenshot_path.read_bytes()


def usb_input_topology(qmp):
    """Report whether the USB HID devices are QEMU's current input handlers.

    This is the check the 20261122 HID harness did before injecting input: with
    -machine pc,i8042=off the USB keyboard/mouse must be the current handlers,
    otherwise a key or pointer event falls back to the fixed text console and
    QEMU 11.1 aborts with 'qemu-fixed-text-console.device not found'.
    """
    usb_info = hmp(qmp, "info usb")
    mice_info = hmp(qmp, "info mice")
    keyboard_ok = "QEMU USB Keyboard" in usb_info
    mouse_ok = "QEMU USB Mouse" in usb_info and "HID Mouse" in mice_info
    return keyboard_ok, mouse_ok, usb_info.strip(), mice_info.strip()


def should_check_usb_input_topology(args, config):
    return bool(args.input_rounds and not config["ps2"] and
                not args.input_device)


def can_inject_input_after_boot(visible_screen_started, qemu_stop_detected,
                                qemu_process_exited_early, qmp_status_error):
    """Allow input diagnostics after a desktop frame, even if its clock stalls."""
    return (visible_screen_started is not None and
            not qemu_stop_detected and
            not qemu_process_exited_early and
            not qmp_status_error)


def resolve_boot_menu_keys(args):
    """Return explicit boot keys or the BOOT.CFG key matching the QEMU HCD.

    O monitor de arranque MINIX mostra a contagem ("Choose an option; RETURN
    for default; SPACE to stop countdown"). A primeira tecla TEM de parar a
    contagem -- se for uma tecla valida, escolhe logo a opcao; se for invalida
    (SPACE), cai no menu interactivo e so depois se digita o numero. Enviar o
    numero directamente corria o risco de ele ser consumido a parar a contagem
    e o RETURN seguinte escolher a opcao por omissao. Por isso a sequencia
    automatica comeca por SPACE (parar), espera, e envia o numero + RETURN.
    """
    if args.boot_sendkeys:
        return args.boot_sendkeys
    if args.auto_select_boot_hcd:
        key = BOOT_MENU_HCD_KEYS[args.usb_controller]
        # Qualquer tecla (SPACE) para a contagem; esperar; numero da opcao;
        # esperar; so depois RETURN. A espera entre passos e o --boot-sendkeys-
        # delay (default 2 s) mais os "sleep:" explicitos aqui.
        return "spc,sleep:2,{},sleep:1,enter".format(key)
    return None


def parse_arguments():
    parser = argparse.ArgumentParser(
        description="Boot a GiroTron image in a local QEMU with QMP control.")
    parser.add_argument("--qemu", default=DEFAULT_QEMU, help="QEMU binary")
    parser.add_argument("--image", required=True, type=Path,
                        help="image to boot (never written: snapshot=on)")
    parser.add_argument("--prefix", required=True, type=Path,
                        help="output prefix for logs and results; captures "
                             "use the image name")
    parser.add_argument("--data-image", type=Path,
                        help="optional second disk (also snapshot=on)")
    parser.add_argument("--ahci", action="store_true",
                        help="attach the second disk (--data-image) to an "
                             "emulated AHCI controller instead of IDE, so the "
                             "guest ahci driver has a SATA disk to publish "
                             "(needs --data-image)")
    parser.add_argument("--usb-storage", type=Path,
                        help="raw image attached as a usb-storage pendrive on "
                             "the selected USB controller (snapshot=on: the "
                             "file on disk stays intact, writes go to an "
                             "overlay)")
    parser.add_argument("--usb-storage-writable", action="store_true",
                        help="attach the pendrive without snapshot so writes "
                             "(HDC format, journal) persist in the file")
    parser.add_argument("--unplug-storage-after", type=float, default=None,
                        metavar="SECONDS",
                        help="remove the pendrive after N seconds (QMP "
                             "device_del), to exercise the usbd URB "
                             "cancellation path")
    parser.add_argument("--usb-controller", choices=tuple(USB_CONTROLLERS),
                        default=QEMU_DEFAULT_USB_CONTROLLER,
                        help="PCI USB host controller QEMU offers to the "
                             "guest: 'ohci' (default, 3 ports), 'xhci' "
                             "(4 ports), 'ehci' (6 ports) or 'uhci' "
                             "(2 ports). The guest boot-menu HCD selection "
                             "must match the controller selected here")
    parser.add_argument("--memory-mib", type=int, default=1024)
    parser.add_argument("--cpus", type=int, default=QEMU_DEFAULT_CPUS)
    parser.add_argument("--cpu-model", default=QEMU_DEFAULT_CPU_MODEL,
                        metavar="MODEL",
                        help="QEMU CPU model (default: Opteron_G5, an AMD "
                             "approximation; not the HP system's exact CPU)")
    parser.add_argument("--machine", choices=("q35", "pc"),
                        default=QEMU_DEFAULT_MACHINE,
                        help="QEMU chipset profile (default: q35/ICH9; "
                             "QEMU does not emulate the HP system's AMD FCH)")
    parser.add_argument("--rtc-base", choices=("localtime", "utc"),
                        default="localtime",
                        help="guest RTC base (default: localtime, using the "
                             "host's current date and time)")
    parser.add_argument("--vga-model", choices=QEMU_VGA_MODELS,
                        default=QEMU_DEFAULT_VGA,
                        help="QEMU display adapter (default: ati-vga, an ATI "
                             "approximation, not a Radeon R7)")
    parser.add_argument("--net-model", choices=("none", "e1000", "rtl8139",
        "virtio"), default="none", metavar="MODEL",
        help="placa de rede emulada (omissao none; e1000/rtl8139/virtio)")
    parser.add_argument("--qmp-port", type=int, default=0, metavar="PORT",
                        help="fixed TCP port for the QMP monitor; 0 (default) "
                             "asks the OS for a free one. Pinning it makes a "
                             "run reproducible and avoids the oddly low ports "
                             "the OS sometimes hands out, which the guest "
                             "cannot rely on")
    parser.add_argument("--accel", default="kvm",
                        help="QEMU accelerator (default: kvm, para o AVX/xsetbv "
                             "funcionar; recua para tcg quando o binario nao "
                             "suporta kvm)")
    parser.add_argument("--max-seconds", type=int, default=480,
                        help="give up waiting for the desktop after this")
    parser.add_argument("--post-desktop-seconds", type=int, default=30,
                        help="keep running after the desktop is ready")
    parser.add_argument("--post-input-seconds", type=int, default=0,
                        help="keep QEMU running after input injection so "
                             "delivered events can be observed")
    parser.add_argument("--input-rounds", type=int, default=0,
                        help="keyboard/mouse rounds to inject (0 disables). "
                             "Use --vnc for RFB input to active USB handlers; "
                             "--input-device selects QMP console ids")
    parser.add_argument("--input-delay", type=float, default=0.0,
                        help="seconds to wait after desktop readiness before "
                             "injecting keyboard/mouse events")
    parser.add_argument("--vnc", type=int, default=None, metavar="PORT",
                        help="expose VNC on TCP port 5900-5999 for RFB input "
                             "injection; SDL remains visible when selected")
    parser.add_argument("--input-device", default=None, metavar="KEY[:MOUSE]",
                        help="QMP input-console id(s), not USB device ids; "
                             "USB HIDs should be tested through --vnc")
    parser.add_argument("--input-timeout", type=float, default=8.0,
                        help="QMP timeout while injecting input events")
    parser.add_argument("--sendkeys", default=None, metavar="SEQ",
                        help="comma separated HMP sendkey names sent after the "
                             "desktop is ready, e.g. 'tab,right,enter'")
    parser.add_argument("--boot-sendkeys", default=None, metavar="SEQ",
                        help="send HMP keys after QEMU resumes to choose a "
                             "MINIX boot-monitor entry by numeric menu key, "
                             "e.g. '6,enter'")
    parser.add_argument("--boot-sendkeys-delay", type=float, default=2.0,
                        help="seconds after QEMU resumes before sending "
                             "--boot-sendkeys (default: 2)")
    parser.add_argument("--auto-select-boot-hcd", action="store_true",
                        help="select the canonical BOOT.CFG menu key matching "
                             "--usb-controller; --boot-sendkeys overrides it")
    parser.add_argument("--pre-desktop-sendkeys", default=None, metavar="SEQ",
                        help="send HMP keys after the VBE handoff but before "
                             "the first desktop frame, for early-input testing")
    parser.add_argument("--pre-desktop-mouse", action="store_true",
                        help="inject PS/2 mouse motion and a click after VBE "
                             "handoff but before the first desktop frame")
    parser.add_argument("--sendkeys-delay", type=float, default=0.8,
                        help="seconds between two --sendkeys steps; the default "
                             "gives the MINIX input server time to deliver the "
                             "key before the next one (default: 0.8)")
    parser.add_argument("--ps2", action="store_true",
                        help="keep the PC PS/2 controller (i8042) enabled, so the "
                             "guest also has a PS/2 keyboard and mouse next to "
                             "the USB HID devices. The default disables it to "
                             "force every input through USB HID")
    parser.add_argument("--display", choices=("none", "sdl"), default="sdl",
                        help="the default 'sdl' opens the QEMU window so "
                             "every state is visible (regra: emular sempre "
                             "visivel); 'none' is headless for auxiliary "
                             "checks only")
    parser.add_argument("--shots", action="store_true",
                        help="take one screenshot after each --sendkeys step")
    parser.add_argument("--wait-marker", default=None, metavar="TEXT",
                        help="wait for this serial marker before injecting "
                             "input or sending --sendkeys")
    parser.add_argument("--wait-marker-timeout", type=float, default=180.0,
                        help="seconds to wait for --wait-marker")
    parser.add_argument("--usb-hid", choices=("both", "kbd", "mouse", "none"),
                        default="both",
                        help="which USB HID devices to attach; 'kbd' keeps the "
                             "keyboard (sendkeys) while leaving the pendrive as "
                             "the only storage device")
    parser.add_argument("--no-usb-hid", action="store_true",
                        help="deprecated alias for --usb-hid none")
    parser.add_argument("--title", default=QEMU_TARGET_LABEL)
    parser.add_argument("--debugcon", action="store_true",
                        help="capture QEMU debug-port 0xe9 output to a log")
    parser.add_argument("--qemu-trace", action="store_true",
                        help="capture CPU resets, interrupts, and guest errors")
    parser.add_argument("--qmp-diagnostic-command", action="append", default=[],
                        metavar="HMP_COMMAND",
                        help="append an HMP command and its output to the QMP "
                             "diagnostic; repeat to add commands")
    parser.add_argument("--qmp-diagnostic-interval", type=float, default=0.0,
                        metavar="SECONDS",
                        help="also capture the configured HMP diagnostics "
                             "periodically while QEMU is running")
    parser.add_argument("--force", action="store_true",
                        help="run even if another QEMU is already running")
    args = parser.parse_args()
    if args.vnc is not None and args.input_device is not None:
        parser.error("--input-device is for QMP input; VNC uses RFB events")
    if args.post_input_seconds < 0:
        parser.error("--post-input-seconds must be non-negative")
    if args.qmp_diagnostic_interval < 0:
        parser.error("--qmp-diagnostic-interval must be non-negative")
    if args.qmp_diagnostic_interval and not args.qmp_diagnostic_command:
        parser.error("--qmp-diagnostic-interval requires at least one "
                     "--qmp-diagnostic-command")
    return args


def prepare_outputs(args):
    prefix = args.prefix
    prefix.parent.mkdir(parents=True, exist_ok=True)
    screenshot_base = next_screenshot_base(args.image, prefix.parent)
    paths = {
        "serial_log": Path(str(prefix) + ".serial.log"),
        "screenshot": Path(str(screenshot_base) + ".ppm"),
        "stdout_log": Path(str(prefix) + ".stdout.log"),
        "stderr_log": Path(str(prefix) + ".stderr.log"),
        "command_log": Path(str(prefix) + ".qemu-command.txt"),
        "results_log": Path(str(prefix) + ".results.txt"),
    }
    if args.debugcon:
        paths["debugcon_log"] = Path(str(prefix) + ".debugcon.log")
    if args.qemu_trace:
        paths["qemu_trace_log"] = Path(str(prefix) + ".qemu-trace.log")
    if args.qmp_diagnostic_interval:
        paths["qmp_samples_log"] = Path(str(prefix) + ".qmp-samples.txt")
    for key in ("serial_log", "stdout_log", "stderr_log",
                "command_log", "results_log", "debugcon_log",
                "qemu_trace_log", "qmp_samples_log"):
        if key not in paths:
            continue
        if paths[key].exists():
            paths[key].unlink()
    return paths


def next_screenshot_base(image_path, output_directory):
    """Use the source image stem, numbering captures only when names exist."""
    image_stem = Path(image_path).stem
    counter = 1
    while True:
        suffix = "" if counter == 1 else "-{:02d}".format(counter)
        candidate = Path(output_directory) / (image_stem + suffix)
        candidate_text = str(candidate)
        has_capture = (
            Path(candidate_text + ".ppm").exists() or
            Path(candidate_text + ".png").exists() or
            any(candidate.parent.glob(candidate.name + ".step*.ppm")))
        if not has_capture:
            return candidate
        counter += 1


def main():
    args = parse_arguments()
    if not args.image.is_file():
        sys.stderr.write("image not found: {}\n".format(args.image))
        return 2
    existing = running_qemu_count()
    if existing and not args.force:
        sys.stderr.write(
            "{} qemu-system-i386 process(es) already running; stop them or "
            "use --force\n".format(existing))
        return 3

    paths = prepare_outputs(args)
    resolved_accel = args.accel
    if resolved_accel == "kvm" and not kvm_supported(args.qemu):
        print("kvm indisponivel neste QEMU; a recuar para tcg,thread=multi",
              flush=True)
        resolved_accel = "tcg,thread=multi"
    config = {
        "qemu": args.qemu,
        "image": str(args.image.resolve()),
        "data_image": str(args.data_image.resolve()) if args.data_image else "",
        "ahci": bool(args.ahci),
        "usb_storage": str(args.usb_storage.resolve()) if args.usb_storage
        else "",
        "usb_writable": bool(args.usb_storage_writable),
        "serial_log": str(paths["serial_log"].resolve()),
        "debugcon_log": (str(paths["debugcon_log"].resolve())
                         if args.debugcon else ""),
        "qemu_trace_log": (str(paths["qemu_trace_log"].resolve())
                           if args.qemu_trace else ""),
        "memory_mib": args.memory_mib,
        "cpus": args.cpus,
        "cpu_model": args.cpu_model,
        "machine_model": args.machine,
        "rtc_base": args.rtc_base,
        "vga_model": args.vga_model,
        "net_model": args.net_model,
        "usb_hid": "none" if args.no_usb_hid else args.usb_hid,
        "ps2": args.ps2,
        "usb_controller": args.usb_controller,
        "vnc": args.vnc,
        "title": args.title,
        "accel": resolved_accel,
        "display": args.display,
        "qmp_port": args.qmp_port if args.qmp_port else free_port(),
    }

    try:
        command = build_qemu_args(config)
    except ValueError as problem:
        sys.stderr.write("{}\n".format(problem))
        return 2
    paths["command_log"].write_text(json.dumps(command, indent=2),
                                    encoding="utf-8")
    print("image : {}".format(config["image"]))
    print("serial: {}".format(paths["serial_log"]))
    print("usb controller: {}".format(config["usb_controller"]))
    print("usb hid attached: {}".format(config["usb_hid"]))
    print("qmp port: {}".format(config["qmp_port"]))

    started = time.time()
    with open(paths["stdout_log"], "wb") as out, \
            open(paths["stderr_log"], "wb") as err:
        process = subprocess.Popen(command, stdout=out, stderr=err)

    desktop_seconds = None
    visible_screen_started = None
    visible_screen_samples = 0
    visible_hold_seconds = 0.0
    visible_hold_passed = False
    visible_failure_reason = ""
    screenshot_written = False
    png_path = None
    rounds_sent = 0
    pre_desktop_input_sent = False
    dark_since = None
    saw_nonblack = False
    prev_visible_clock_sig = None
    prev_frame_hash = None
    unplugged_seconds = None
    qemu_status = "not_started"
    qemu_stop_detected = False
    qemu_stop_reason = ""
    qemu_process_exited_early = False
    qemu_exit_code = None
    qmp_status_error = ""
    boot_menu_keys_sent = []
    boot_menu_sequence = resolve_boot_menu_keys(args)
    next_qmp_diagnostic = started
    try:
        qmp = Qmp("127.0.0.1", config["qmp_port"])
        qmp.execute("cont")
        try:
            current_status = query_qemu_status(qmp)
            qemu_status = current_status.get("status", "unknown")
            if qemu_status_is_stopped(current_status):
                qemu_stop_detected = True
                qemu_stop_reason = "QMP reports {}".format(qemu_status)
                print("QEMU STOP detected after continue; invalidating boot",
                      flush=True)
        except (QmpError, OSError) as problem:
            qemu_status = "unavailable"
            qmp_status_error = str(problem)
            print("QMP status unavailable; invalidating boot: {}".format(
                problem), flush=True)
        if boot_menu_sequence and not qemu_stop_detected and not qmp_status_error:
            try:
                boot_menu_keys_sent = send_boot_menu_keys(
                    qmp, boot_menu_sequence, args.boot_sendkeys_delay,
                    args.sendkeys_delay)
                print("boot sendkeys sent: {}".format(
                    ",".join(boot_menu_keys_sent)), flush=True)
            except (QmpError, OSError, ValueError) as problem:
                qmp_status_error = "boot-menu input failed: {}".format(problem)
                print("boot-menu input failed; invalidating boot: {}".format(
                    problem), flush=True)
        max_deadline = started + args.max_seconds
        deadline = max_deadline
        next_visibility_sample = started
        vbe_handoff_seconds = None
        while time.time() < deadline:
            if qemu_stop_detected or qmp_status_error:
                break
            if process.poll() is not None:
                qemu_process_exited_early = True
                qemu_exit_code = process.returncode
                qemu_status = "exited"
                qemu_stop_reason = (
                    "QEMU exited before the visible boot test completed")
                print("QEMU exited early: {}".format(process.returncode),
                      flush=True)
                break
            try:
                current_status = query_qemu_status(qmp)
            except (QmpError, OSError) as problem:
                qemu_status = "unavailable"
                qmp_status_error = str(problem)
                print("QMP status unavailable; invalidating boot: {}".format(
                    problem), flush=True)
                break
            qemu_status = current_status.get("status", "unknown")
            if qemu_status_is_stopped(current_status):
                qemu_stop_detected = True
                qemu_stop_reason = "QMP reports {}".format(qemu_status)
                print("QEMU STOP detected; invalidating visible boot",
                      flush=True)
                break
            now = time.time()
            text = read_text(paths["serial_log"])
            if vbe_handoff_seconds is None:
                vbe_seen = "GiroTron: VBE em accao" in text
                if not vbe_seen and paths.get("debugcon_log"):
                    # O eco da serial esta gated: usa o debugcon do RS. O servico
                    # fb publicado marca o momento em que o modo VBE e posto.
                    debugcon_text = read_text(paths["debugcon_log"])
                    vbe_seen = "RS_UP_SERVICE: fb" in debugcon_text
                if vbe_seen:
                    vbe_handoff_seconds = now - started
                    print("VBE handoff detected after {:.0f} s".format(
                        vbe_handoff_seconds), flush=True)
            if now >= next_visibility_sample:
                try:
                    frame = capture_framebuffer_ppm(qmp, paths["screenshot"])
                except (QmpError, OSError) as problem:
                    visible_failure_reason = (
                        "could not capture framebuffer for visibility check: "
                        "{}".format(problem))
                    print(visible_failure_reason, flush=True)
                    break
                screen_visible = ppm_is_girotron_desktop(frame)
                frame_dark = ppm_is_dark(frame)
                if not frame_dark:
                    saw_nonblack = True
                if screen_visible:
                    clock_sig = ppm_clock_signature(frame)
                    frame_hash = hash(frame)
                    visible_screen_samples += 1
                    if visible_screen_started is None:
                        visible_screen_started = now
                        prev_visible_clock_sig = clock_sig
                        prev_frame_hash = frame_hash
                        dark_since = None
                        deadline = min(
                            max_deadline,
                            now + VISIBLE_BOOT_HOLD_SECONDS +
                            2 * VISIBLE_SCREEN_SAMPLE_SECONDS)
                        print(
                            "GiroTron desktop visual detected; checking "
                            "{} seconds of visibility".format(
                                VISIBLE_BOOT_HOLD_SECONDS),
                            flush=True)
                    else:
                        # So declarar o relogio congelado quando o FRAME INTEIRO
                        # esta identico: um desktop travado e totalmente
                        # estatico. Se uma tecla/menu/dialogo mudou a
                        # interface, o frame difere e NAO e falso positivo.
                        if (clock_sig is not None and
                                prev_visible_clock_sig is not None and
                                clock_sig == prev_visible_clock_sig and
                                prev_frame_hash is not None and
                                frame_hash == prev_frame_hash):
                            visible_failure_reason = (
                                "taskbar clock frozen between two samples "
                                "(>2 s without ticking): desktop hung / "
                                "internal error")
                            print(visible_failure_reason, flush=True)
                            if os.environ.get("GIROTRON_CLOCK_KEEP_RUNNING",
                                    "0") != "1":
                                break
                        prev_visible_clock_sig = clock_sig
                        prev_frame_hash = frame_hash
                        if (now - visible_screen_started >=
                                VISIBLE_BOOT_HOLD_SECONDS):
                            visible_hold_seconds = now - visible_screen_started
                            visible_hold_passed = True
                            print(
                                "GiroTron desktop remained visible for "
                                "{:.0f} s".format(
                                    now - visible_screen_started),
                                flush=True)
                            break
                        visible_hold_seconds = max(
                            visible_hold_seconds,
                            now - visible_screen_started)
                elif visible_screen_started is not None:
                    visible_failure_reason = (
                        "framebuffer stopped matching the GiroTron desktop "
                        "before the 60-second hold completed")
                    print(visible_failure_reason, flush=True)
                    break
                else:
                    # Regra: depois do VBE (servico fb / driver de video posto),
                    # se a tela continuar escura 60 s sem aparecer a interface,
                    # abortar como FALHA.
                    if (vbe_handoff_seconds is not None and
                            now - started - vbe_handoff_seconds >=
                            VISIBLE_BOOT_HOLD_SECONDS):
                        visible_failure_reason = (
                            "no GiroTron desktop frame appeared within "
                            "60 s of VBE activation (dark screen after VBE)")
                        print(visible_failure_reason, flush=True)
                        break
                next_visibility_sample = (
                    now + VISIBLE_SCREEN_SAMPLE_SECONDS)
            if (args.qmp_diagnostic_interval and
                    time.time() >= next_qmp_diagnostic):
                diagnostic_parts = [
                    "QMP sample after {:.1f}s".format(time.time() - started)
                ]
                for command_line in args.qmp_diagnostic_command:
                    try:
                        output = hmp(qmp, command_line)
                    except (QmpError, OSError) as problem:
                        output = "ERROR: {}".format(problem)
                        print("QMP diagnostic command {!r} failed: {}".format(
                            command_line, problem), flush=True)
                    diagnostic_parts.append(
                        "HMP {}\n{}".format(command_line, output))
                with open(paths["qmp_samples_log"], "a",
                          encoding="utf-8") as sample_log:
                    sample_log.write("\n\n".join(diagnostic_parts) + "\n\n")
                next_qmp_diagnostic = (
                    time.time() + args.qmp_diagnostic_interval)
            text = read_text(paths["serial_log"])
            if ((args.pre_desktop_sendkeys or args.pre_desktop_mouse) and
                    not pre_desktop_input_sent and
                    vbe_handoff_waiting_for_first_frame(text)):
                qmp.set_timeout(args.input_timeout)
                if args.pre_desktop_sendkeys:
                    try:
                        keys = send_keys(qmp, args.pre_desktop_sendkeys,
                                         args.sendkeys_delay)
                        print("pre-desktop sendkeys sent: {}".format(
                            ",".join(keys)), flush=True)
                    except (QmpError, OSError) as problem:
                        print("pre-desktop sendkeys failed: {}".format(
                            problem), flush=True)
                if args.pre_desktop_mouse:
                    try:
                        hmp(qmp, "mouse_move 40 30 0")
                        hmp(qmp, "mouse_button 1")
                        hmp(qmp, "mouse_button 0")
                        print("pre-desktop mouse movement/click injected",
                              flush=True)
                    except (QmpError, OSError) as problem:
                        print("pre-desktop mouse injection failed: {}".format(
                            problem), flush=True)
                pre_desktop_input_sent = True
                qmp.set_timeout(20.0)
            if desktop_seconds is None and desktop_is_ready(text):
                desktop_seconds = time.time() - started
                print("desktop ready after {:.0f} s".format(desktop_seconds))
                deadline = min(deadline,
                               time.time() + max(
                                   args.post_desktop_seconds,
                                   VISIBLE_BOOT_HOLD_SECONDS +
                                   2 * VISIBLE_SCREEN_SAMPLE_SECONDS))
            # Remocao do pendrive a meio: exercita o cancelamento de URB do
            # usbd (fila por pipe). Um URB em fila para um dispositivo que
            # desapareceu tem de ser concluido com ENODEV, senao o
            # usb_storage fica bloqueado e o sistema de ficheiros com ele.
            if (args.unplug_storage_after is not None and
                    unplugged_seconds is None and config["usb_storage"] and
                    time.time() - started >= args.unplug_storage_after):
                try:
                    qmp.execute("device_del", id="usbstick")
                    unplugged_seconds = time.time() - started
                    print("pendrive removed after {:.0f} s".format(
                        unplugged_seconds), flush=True)
                except QmpError as problem:
                    print("pendrive removal failed: {}".format(problem),
                          flush=True)
                    unplugged_seconds = -1.0
            time.sleep(0.2 if (args.pre_desktop_sendkeys or
                               args.pre_desktop_mouse) and
                       not pre_desktop_input_sent else 2)
        if not visible_hold_passed and not visible_failure_reason:
            if visible_screen_started is not None:
                visible_failure_reason = (
                    "QEMU ended before the 60-second visible-screen hold "
                    "completed")
            else:
                visible_failure_reason = (
                    "no GiroTron desktop framebuffer was detected before "
                    "the QEMU test deadline")
        if not visible_hold_passed:
            print("visible boot test failed: {}".format(
                visible_failure_reason), flush=True)
        if not can_inject_input_after_boot(
                visible_screen_started, qemu_stop_detected,
                qemu_process_exited_early, qmp_status_error):
            args.input_rounds = 0
            args.sendkeys = None
            args.wait_marker = None
        if should_check_usb_input_topology(args, config):
            qmp.set_timeout(args.input_timeout)
            try:
                keyboard_ok, mouse_ok, usb_info, mice_info = \
                    usb_input_topology(qmp)
                print("topology: keyboard_ok={} mouse_ok={}".format(
                    keyboard_ok, mouse_ok), flush=True)
                print("  info usb : {}".format(usb_info.replace("\r\n", " | ")),
                      flush=True)
                print("  info mice: {}".format(mice_info.strip()), flush=True)
                if not (keyboard_ok and mouse_ok):
                    print("skipping input injection: the USB HID devices are "
                          "not QEMU's current input handlers; an event would "
                          "fall back to the fixed text console and abort "
                          "QEMU 11.1", flush=True)
                    args.input_rounds = 0
            except (QmpError, OSError) as problem:
                print("topology check failed: {}".format(problem), flush=True)
                args.input_rounds = 0
        elif args.input_rounds and not config["ps2"]:
            print("using explicit QMP input device(s); topology check skipped",
                  flush=True)
        elif args.input_rounds:
            print("PS/2 enabled; testing keyboard and mouse through the "
                  "legacy input path", flush=True)
        qmp.set_timeout(30.0)
        if args.wait_marker:
            deadline = time.time() + args.wait_marker_timeout
            print("waiting for marker: {}".format(args.wait_marker),
                  flush=True)
            while time.time() < deadline:
                if args.wait_marker in read_text(paths["serial_log"]):
                    print("marker found", flush=True)
                    break
                if process.poll() is not None:
                    break
                time.sleep(1)
            else:
                print("marker not found before timeout", flush=True)
        if args.input_rounds:
            if args.input_delay > 0:
                print("waiting {:.1f}s for input services before injection"
                      .format(args.input_delay), flush=True)
            qmp.set_timeout(args.input_timeout)
            try:
                if args.input_delay > 0:
                    wait_for_input_services(qmp, args.input_delay)
                if args.vnc is not None:
                    vnc = VncClient("127.0.0.1", args.vnc,
                                    timeout=args.input_timeout)
                    try:
                        rounds_sent = vnc.input_rounds(args.input_rounds, 1.0)
                    finally:
                        vnc.close()
                else:
                    key_device, mouse_device = split_input_device(
                        args.input_device)
                    rounds_sent = input_rounds(qmp, args.input_rounds, 1.0,
                                               key_device, mouse_device)
                print("input rounds injected: {}".format(rounds_sent),
                      flush=True)
            except (QmpError, OSError) as problem:
                print("input injection failed: {}".format(problem), flush=True)
            time.sleep(2)
        keys_sent = []
        if args.sendkeys:
            try:
                keys_sent = send_keys(qmp, args.sendkeys,
                                      args.sendkeys_delay,
                                      shots=args.shots,
                                      shot_prefix=str(paths["screenshot"])[:-4])
                print("sendkeys sent: {}".format(",".join(keys_sent)),
                      flush=True)
                time.sleep(3)
            except (QmpError, OSError) as problem:
                print("sendkeys failed: {}".format(problem), flush=True)
        if args.post_input_seconds:
            print("observing input for {}s".format(args.post_input_seconds),
                  flush=True)
            time.sleep(args.post_input_seconds)
        try:
            hmp(qmp, "screendump " + str(paths["screenshot"].resolve()))
            screenshot_written = paths["screenshot"].is_file()
        except (QmpError, OSError):
            screenshot_written = False
        if not screenshot_written:
            try:
                answer = qmp.execute(
                    "screendump",
                    filename=str(paths["screenshot"].resolve()))
                screenshot_written = "error" not in answer
            except (QmpError, OSError) as problem:
                print("screendump failed: {}".format(problem), flush=True)
        png_path = None
        if screenshot_written:
            try:
                png_path = convert_to_png(paths["screenshot"])
            except (OSError, ValueError) as problem:
                print("png conversion failed: {}".format(problem), flush=True)
        try:
            diagnostic_parts = [
                "INFO REGISTERS\n{}".format(hmp(qmp, "info registers")),
                "KERNEL MESSAGES\n{}".format(hmp(qmp, "xp/3036cb 0x433d00")),
            ]
            for command in ("query-status", "query-cpus-fast", "query-cpus"):
                try:
                    output = qmp.execute(command)
                except (QmpError, OSError) as problem:
                    output = {"error": str(problem)}
                diagnostic_parts.append(
                    "QMP {}\n{}".format(
                        command, json.dumps(output, indent=2, sort_keys=True)))
            for command_line in args.qmp_diagnostic_command:
                try:
                    output = hmp(qmp, command_line)
                except (QmpError, OSError) as problem:
                    output = "ERROR: {}".format(problem)
                    print("QMP diagnostic command {!r} failed: {}".format(
                        command_line, problem), flush=True)
                diagnostic_parts.append(
                    "HMP {}\n{}".format(command_line, output))
            Path(str(paths["serial_log"]) + ".qmp-diagnostic.txt").write_text(
                "\n".join(diagnostic_parts), encoding="utf-8")
        except (QmpError, OSError) as problem:
            print("QMP diagnostic capture failed: {}".format(problem),
                  flush=True)
        try:
            qmp.execute("quit")
        except (QmpError, OSError):
            pass
        qmp.close()
    finally:
        try:
            process.wait(timeout=20)
        except subprocess.TimeoutExpired:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()

    elapsed = time.time() - started
    text = read_text(paths["serial_log"])
    visible_boot_passed = (
        visible_hold_passed and not qemu_stop_detected and
        not qemu_process_exited_early and not qmp_status_error)
    internal_log_text = text
    if args.debugcon:
        internal_log_text += read_text(paths["debugcon_log"])
    internal_failure_markers = [
        marker for marker in INTERNAL_FAILURE_MARKERS
        if marker in internal_log_text
    ]
    problems = [line.strip() for line in text.splitlines()
                if ("panic" in line.lower() or
                    "USB transfer failed" in line or
                    "device setup or report processing failed" in line or
                    "ignored" in line.lower() or
                    "rejected" in line.lower())]
    counters = [line.strip() for line in text.splitlines()
                if "GIROTRON_INPUT_SOURCES" in line]

    report = [
        "status=local QEMU run finished",
        "visible_boot_test={}".format(
            "true" if visible_boot_passed else "false"),
        "visible_boot_hold_seconds={}".format(
            "" if visible_screen_started is None else
            "{:.0f}".format(visible_hold_seconds)),
        "visible_screen_samples={}".format(visible_screen_samples),
        "visible_screen_start_seconds={}".format(
            "" if visible_screen_started is None else
            "{:.0f}".format(visible_screen_started - started)),
        "visible_boot_failure_reason={}".format(
            "" if visible_boot_passed else visible_failure_reason),
        "internal_boot_status={}".format(
            "errors_detected" if internal_failure_markers else
            "not_detected_by_known_markers"),
        "internal_failure_markers={}".format(json.dumps(
            internal_failure_markers)),
        "qemu_status={}".format(qemu_status),
        "qemu_stop_detected={}".format(qemu_stop_detected),
        "qemu_stop_reason={}".format(qemu_stop_reason),
        "qemu_process_exited_early={}".format(qemu_process_exited_early),
        "qemu_exit_code={}".format(
            "" if qemu_exit_code is None else qemu_exit_code),
        "qmp_status_error={}".format(qmp_status_error),
        "target_hardware={}".format(QEMU_TARGET_LABEL),
        "hardware_emulation=approximation_only (QEMU does not emulate the HP 2014 BIOS, AMD FCH, or Radeon R7)",
        "qemu_firmware=SeaBIOS (not the HP 2014 BIOS)",
        "qemu_machine={}".format(config.get("machine_model",
                                            QEMU_DEFAULT_MACHINE)),
        "qemu_rtc=base={}".format(config.get("rtc_base", "localtime")),
        "qemu_chipset={}".format(
            "Intel Q35/ICH9 approximation; AMD FCH not emulated"
            if config.get("machine_model", QEMU_DEFAULT_MACHINE) == "q35"
            else "Intel i440FX/PIIX compatibility machine"),
        "qemu_cpu={}".format(config["cpu_model"] or "QEMU default"),
        "qemu_cpus={}".format(config["cpus"]),
        "qemu_accel={}".format(config["accel"]),
        "qemu_vga={}".format(
            "ati-vga (ATI approximation; not Radeon R7)"
            if config.get("vga_model", QEMU_DEFAULT_VGA) == "ati"
            else "std (generic VBE VGA)"),
        "image={}".format(config["image"]),
        "usb_hid_attached={}".format(config["usb_hid"]),
        "usb_controller={}".format(config["usb_controller"]),
        "usb_storage={}".format(config["usb_storage"]),
        "vnc={}".format(config["vnc"] if config["vnc"] is not None else ""),
        "i8042={}".format("on" if ps2_controller_enabled(config) else "off"),
        "qmp_port={}".format(config["qmp_port"]),
        "elapsed_seconds={:.0f}".format(elapsed),
        "desktop_seconds={}".format(
            "" if desktop_seconds is None else "{:.0f}".format(desktop_seconds)),
        "screenshot={} written={}".format(paths["screenshot"],
                                          screenshot_written),
        "screenshot_png={}".format(png_path if png_path else ""),
        "input_rounds_sent={}".format(rounds_sent),
        "sendkeys_sent={}".format(",".join(keys_sent)),
        "input_delay_seconds={}".format(args.input_delay),
        "post_input_seconds={}".format(args.post_input_seconds),
        "boot_menu_keys_sent={}".format(",".join(boot_menu_keys_sent)),
        "boot_markers={}".format(json.dumps(
            first_line_numbers(text, BOOT_MARKERS), sort_keys=True)),
        "usb_markers={}".format(json.dumps(
            first_line_numbers(text, USB_MARKERS), sort_keys=True)),
        "pendrive_markers={}".format(json.dumps(
            first_line_numbers(text, PENDRIVE_MARKERS), sort_keys=True)),
        "input_markers={}".format(json.dumps(
            first_line_numbers(text, INPUT_MARKERS), sort_keys=True)),
        "usb_state={}".format(json.dumps(
            first_line_numbers(text, USB_STATE_MARKERS), sort_keys=True)),
        "usb_controller_markers={}".format(json.dumps(
            first_line_numbers(text, USB_CONTROLLER_MARKERS), sort_keys=True)),
        "storage_markers={}".format(json.dumps(
            first_line_numbers(text, STORAGE_MARKERS), sort_keys=True)),
        "usb_cancel_markers={}".format(json.dumps(
            first_line_numbers(text, USB_CANCEL_MARKERS), sort_keys=True)),
        "unplugged_seconds={}".format(
            "" if unplugged_seconds is None else
            "{:.0f}".format(unplugged_seconds)),
        "usb_scan_lines={}".format(json.dumps(
            [line.strip() for line in text.splitlines()
             if any(marker in line for marker in USB_SCAN_MARKERS)][-6:])),
        "input_counters={}".format(json.dumps(counters[-4:])),
        "problem_lines={}".format(json.dumps(problems[:8])),
        "qemu_command={}".format(paths["command_log"]),
        "serial_log={}".format(paths["serial_log"]),
        "debugcon_log={}".format(paths.get("debugcon_log", "")),
        "results={}".format(paths["results_log"]),
    ]
    report_text = "\n".join(report) + "\n"
    paths["results_log"].write_text(report_text, encoding="utf-8")
    print(report_text, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
