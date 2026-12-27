import argparse
import csv
import json
import os
import re
import socket
import subprocess
import sys
import time
from pathlib import Path


ERROR_PATTERNS = (
    re.compile(r"fs cache: I/O error"),
    re.compile(r"blockdriver: iovec"),
    re.compile(r"GIROTRON_IMGRD: vector validation="),
    re.compile(r"verify_grant: grant failed: invalid"),
    re.compile(r"grant verify failed:"),
    re.compile(r"verify_grant: grant verify failed"),
    re.compile(r"grant \d+ verify to copy .* failed: err"),
)
READY_PATTERN = re.compile(r"GiroTron Desktop: pronto em \d+x\d+")
QEMU_ACCELERATOR = "tcg,thread=multi"


def write_summary(path, results):
    with path.open("w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, fieldnames=results[0].keys())
        writer.writeheader()
        writer.writerows(results)


class QMP:
    def __init__(self, port, process):
        deadline = time.monotonic() + 30
        self.socket = None
        while time.monotonic() < deadline:
            if process.poll() is not None:
                raise RuntimeError("QEMU exited before the QMP monitor opened")
            try:
                self.socket = socket.create_connection(("127.0.0.1", port), timeout=1)
                break
            except OSError:
                time.sleep(0.1)
        if self.socket is None:
            raise RuntimeError("Timed out connecting to the QMP monitor")
        self.socket.settimeout(3)
        self.file = self.socket.makefile("rwb", buffering=0)
        greeting = json.loads(self.file.readline())
        if "QMP" not in greeting:
            raise RuntimeError("Invalid QMP greeting")
        self.sequence = 0
        self.command("qmp_capabilities")

    def command(self, name, arguments=None):
        self.sequence += 1
        command_id = self.sequence
        message = {"execute": name, "id": command_id}
        if arguments is not None:
            message["arguments"] = arguments
        self.file.write((json.dumps(message) + "\r\n").encode("ascii"))
        while True:
            response = json.loads(self.file.readline())
            if response.get("id") == command_id:
                if "error" in response:
                    raise RuntimeError(response["error"].get("desc", str(response["error"])))
                return response.get("return")

    def hmp(self, command_line):
        return self.command(
            "human-monitor-command", {"command-line": command_line}
        )

    def menu_visible(self):
        output = self.hmp("xp /4096bx 0xb8000")
        values = [int(value, 16) for value in re.findall(r"0x([0-9a-fA-F]{2})", output)]
        text = bytes(values[::2]).decode("latin1", errors="ignore")
        return "Choose an option" in text or "Choose an option:" in text

    def send_menu_key(self, entry):
        self.command(
            "send-key",
            {
                "keys": [{"type": "qcode", "data": str(entry)}],
                "hold-time": 100,
            },
        )
        self.command(
            "send-key",
            {
                "keys": [{"type": "qcode", "data": "ret"}],
                "hold-time": 100,
            },
        )

    def quit(self):
        try:
            self.command("quit")
        except (OSError, RuntimeError, ValueError, socket.timeout):
            pass
        try:
            self.file.close()
            self.socket.close()
        except OSError:
            pass


def serial_text(path):
    try:
        return path.read_text(errors="replace")
    except FileNotFoundError:
        return ""


def first_error(text):
    for line in text.splitlines():
        if any(pattern.search(line) for pattern in ERROR_PATTERNS):
            return line.strip()
    return ""


def stop_by_pid(pid):
    if os.name == "nt":
        subprocess.run(
            [
                "powershell.exe",
                "-NoProfile",
                "-Command",
                "Stop-Process -Id {} -ErrorAction SilentlyContinue".format(pid),
            ],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
        )
    else:
        os.kill(pid, 15)


def run_case(args, smp, memory, delay, entry, repetition):
    case = "smp{}_mem{}_delay{}_entry{}_run{}".format(
        smp, memory, delay, entry, repetition
    )
    serial_path = args.output_dir / (case + ".serial.log")
    stderr_path = args.output_dir / (case + ".stderr.log")
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        qmp_port = listener.getsockname()[1]

    qemu_args = [
        args.qemu,
        "-name",
        "GiroTron-" + case,
        "-machine",
        "pc",
        "-accel",
        QEMU_ACCELERATOR,
        "-m",
        "{}M".format(memory),
        "-smp",
        str(smp),
        "-drive",
        "if=none,id=bootusb,format=raw,file={},snapshot=on".format(args.image),
        "-device",
        "piix3-usb-uhci",
        "-device",
        "usb-storage,drive=bootusb,bootindex=0",
        "-drive",
        "file={},format=raw,if=ide,index=0,snapshot=on".format(args.data_image),
        "-display",
        "none",
        "-serial",
        "file:{}".format(serial_path),
        "-qmp",
        "tcp:127.0.0.1:{},server=on,wait=off".format(qmp_port),
        "-no-reboot",
        "-no-shutdown",
    ]

    with stderr_path.open("wb") as stderr_file:
        process = subprocess.Popen(
            qemu_args,
            stdout=subprocess.DEVNULL,
            stderr=stderr_file,
        )

    started = time.monotonic()
    qmp = None
    menu_seen = False
    menu_at = None
    status = "timeout"
    detected_error = ""
    error_at = None
    key_sent_at = None
    ready = False

    try:
        qmp = QMP(qmp_port, process)
        menu_deadline = started + min(args.menu_timeout, args.max_seconds)
        while time.monotonic() < menu_deadline:
            if qmp.menu_visible():
                menu_seen = True
                menu_at = time.monotonic()
                break
            time.sleep(0.1)

        if not menu_seen:
            status = "menu_timeout"
        else:
            time.sleep(delay)
            qmp.send_menu_key(entry)
            key_sent_at = time.monotonic()
            deadline = started + args.max_seconds
            while time.monotonic() < deadline:
                text = serial_text(serial_path)
                detected_error = first_error(text)
                if detected_error:
                    status = "first_error"
                    error_at = time.monotonic()
                    break
                ready = bool(READY_PATTERN.search(text))
                if ready:
                    status = "desktop_ready"
                    break
                if process.poll() is not None:
                    status = "qemu_exit"
                    break
                time.sleep(0.1)
            else:
                status = "no_error_before_timeout"
    except (OSError, RuntimeError, ValueError, socket.timeout) as error:
        status = "harness_error:{}".format(error)
        key_sent_at = None
    finally:
        final_text = serial_text(serial_path)
        if not detected_error:
            detected_error = first_error(final_text)
            if detected_error:
                error_at = time.monotonic()
        if not ready:
            ready = bool(READY_PATTERN.search(final_text))
        if qmp is not None:
            qmp.quit()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            stop_by_pid(process.pid)
            process.wait(timeout=5)

    result = {
        "case": case,
        "smp": smp,
        "memory_mib": memory,
        "menu_delay_seconds": delay,
        "entry": entry,
        "repetition": repetition,
        "accelerator": QEMU_ACCELERATOR,
        "menu_seen": menu_seen,
        "menu_to_key_seconds": (
            round(key_sent_at - menu_at, 2)
            if menu_seen and key_sent_at is not None
            else ""
        ),
        "status": status,
        "first_error_seconds": (
            round(error_at - started, 2) if error_at is not None else ""
        ),
        "desktop_ready": ready,
        "error": detected_error,
        "serial_log": str(serial_path),
        "stderr_log": str(stderr_path),
    }
    return result


def main():
    parser = argparse.ArgumentParser(
        description="Run the QEMU imgrd failure matrix with menu-only QMP keys."
    )
    parser.add_argument("--qemu", required=True, type=Path)
    parser.add_argument("--image", required=True, type=Path)
    parser.add_argument("--data-image", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--repetitions", type=int, default=3)
    parser.add_argument("--max-seconds", type=int, default=480)
    parser.add_argument("--menu-timeout", type=int, default=20)
    parser.add_argument("--cpus", type=int, nargs="+", default=[1, 4])
    parser.add_argument("--memory-mib", type=int, nargs="+", default=[1024, 6144])
    parser.add_argument("--delays", type=int, nargs="+", default=[0, 2, 5])
    parser.add_argument("--entries", type=int, nargs="+", default=[1, 3])
    args = parser.parse_args()

    for path in (args.qemu, args.image, args.data_image):
        if not path.is_file():
            parser.error("file not found: {}".format(path))
    if args.repetitions < 1 or args.max_seconds < 1:
        parser.error("repetitions and max-seconds must be positive")
    args.output_dir.mkdir(parents=True, exist_ok=True)

    results = []
    for smp in args.cpus:
        for memory in args.memory_mib:
            for delay in args.delays:
                for entry in args.entries:
                    for repetition in range(1, args.repetitions + 1):
                        result = run_case(
                            args, smp, memory, delay, entry, repetition
                        )
                        results.append(result)
                        print(
                            "{case}: {status}; first_error={first_error_seconds}; "
                            "desktop={desktop_ready}".format(**result),
                            flush=True,
                        )
                        write_summary(
                            args.output_dir / "girotron-imgrd-matrix.csv",
                            results,
                        )

    summary = args.output_dir / "girotron-imgrd-matrix.csv"
    failures = sum(row["status"] == "first_error" for row in results)
    print(
        "completed={} failures={} matrix={}".format(
            len(results), failures, summary
        ),
        flush=True,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
