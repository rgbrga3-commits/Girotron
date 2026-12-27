#!/usr/bin/env python3
"""Captura de ecra reutilizavel via monitor HMP do QEMU (enquanto o ensaio corre)."""
import socket, subprocess, sys, time
from pathlib import Path

MON = "/tmp/girotron-eolita-mon.sock"
P = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix")

def cmd(s, texto):
    s.sendall((texto + "\n").encode())
    time.sleep(0.6)
    try:
        return s.recv(65536).decode(errors="replace")
    except OSError:
        return ""

def main():
    prefixo = sys.argv[1] if len(sys.argv) > 1 else "shot"
    out = P / "_tools" / "test-results" / (prefixo + ".ppm")
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(10)
    s.connect(MON)
    time.sleep(0.5)
    try: s.recv(65536)
    except OSError: pass
    cmd(s, "stop")
    r = cmd(s, "screendump {}".format(out))
    cmd(s, "cont")
    print("monitor:", r.strip()[:200])
    time.sleep(0.5)
    if out.exists():
        subprocess.run(["python3", str(P / "_tools" / "PpmToPng.py"), str(out)], check=False)
        print("captura:", out, out.stat().st_size)
    else:
        print("FALHOU: sem ppm")

if __name__ == "__main__":
    main()
