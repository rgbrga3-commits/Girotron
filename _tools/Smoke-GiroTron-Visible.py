"""One short visible UI smoke check, not a USB/hardware validation."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("visible", HERE / "tmp-qemu-visible.py")
visible = importlib.util.module_from_spec(spec)
spec.loader.exec_module(visible)


def main():
    image = Path(sys.argv[1]).resolve()
    prefix = Path(sys.argv[2]).resolve()
    seconds = int(sys.argv[3]) if len(sys.argv) > 3 else 240
    prefix.parent.mkdir(parents=True, exist_ok=True)
    port = visible.free_port()
    command = [visible.QEMU, "-name", "GiroTron uiG - verificacao visual",
               "-machine", "pc", "-m", "1024", "-accel", "tcg,thread=multi",
               "-cdrom", str(image), "-boot", "d", "-display", "sdl,gl=off",
               "-nic", "user,model=e1000", "-serial", "file:" + str(prefix) + ".serial.log",
               "-qmp", f"tcp:127.0.0.1:{port},server=on,wait=off",
               "-S", "-no-reboot"]
    Path(str(prefix) + ".command.json").write_text(json.dumps(command, indent=2))
    shots = []
    with open(str(prefix) + ".stderr.log", "w") as errors:
        process = subprocess.Popen(command, stderr=errors, stdout=subprocess.DEVNULL)
        qmp = None
        try:
            qmp = visible.Qmp(port, timeout=120)
            qmp.execute("qmp_capabilities")
            qmp.execute("cont")
            started = time.monotonic()
            sent = False
            next_shot = 30
            while time.monotonic() - started < seconds:
                elapsed = time.monotonic() - started
                if process.poll() is not None:
                    raise RuntimeError(f"QEMU exited early: {process.returncode}")
                if elapsed >= 5 and not sent:
                    qmp.hmp("sendkey ret")
                    sent = True
                if elapsed >= next_shot:
                    path = Path(f"{prefix}.t{next_shot:03d}.ppm")
                    result = qmp.execute("screendump", filename=str(path))
                    if "error" in result:
                        raise RuntimeError(result)
                    shots.append(path)
                    print(f"screenshot: {path}", flush=True)
                    next_shot += 30
                time.sleep(1)
            final = Path(str(prefix) + ".final.ppm")
            qmp.execute("screendump", filename=str(final))
            shots.append(final)
            visible.convert(shots)
        finally:
            if qmp is not None:
                try:
                    qmp.execute("quit")
                except (OSError, RuntimeError):
                    pass
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=10)
    print("Visible smoke finished; inspect screenshots. No hardware claim.")


if __name__ == "__main__":
    main()