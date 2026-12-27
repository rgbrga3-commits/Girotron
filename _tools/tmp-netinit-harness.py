#!/usr/bin/env python3
"""Corre o /etc/girotron-netinit (script real) num sandbox com stubs.

Motivo (2026-12-21): no QEMU o estado da rede fica em `A-LIGAR` para sempre
-- o script nunca chega a escrever CONFIGURADO/SEM-IP. Aqui o script e' o
mesmo do projeto, mas com os caminhos absolutos (/var/run, /etc, /service,
/dev/ip0) apontados para um directoria temporaria e com stubs no PATH para
`service`, `ifconfig`, `dhcpd`, `add_route`, `ping`, `netstat`, `sysenv` e
`date`. Assim ve-se a ORDEM das chamadas e onde o fluxo termina.

Uso: python3 tmp-netinit-harness.py [cenario]
     cenarios: ok (driver e IP), semdriver, preso (service nunca responde),
               falha (service devolve 1)
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "minix/releasetools/girotron-netinit.sh"

STUBS = {
    "service": """#!/bin/sh
echo "STUB service $*" >>"$HARNESS_DIR/chamadas.log"
# $3 e' o caminho do servico (ex.: .../service/e1000)
alvo=$3
case "$alvo" in
*/inet) exit 0 ;;
esac
drv=${alvo##*/}
case "$HARNESS_SCENARIO" in
preso)
    # Nunca responde: reproduz o `service -c up` bloqueado no IPC do RS.
    while :; do sleep 1; done
    ;;
215)
    # So' o e1000 responde 0; os outros devolvem 215 (driver morreu).
    if [ "$drv" = "e1000" ]; then exit 0; else exit 215; fi
    ;;
falha)
    exit 1
    ;;
*)
    exit 0
    ;;
esac
""",
    "ifconfig": """#!/bin/sh
echo "STUB ifconfig $*" >>"$HARNESS_DIR/chamadas.log"
echo "eth0: flags=8863"
echo "        address 10.0.2.15"
echo "        gateway 10.0.2.2"
exit 0
""",
    "dhcpd": """#!/bin/sh
echo "STUB dhcpd $*" >>"$HARNESS_DIR/chamadas.log"
while :; do sleep 1; done
""",
    "add_route": """#!/bin/sh
echo "STUB add_route $*" >>"$HARNESS_DIR/chamadas.log"
exit 0
""",
    "ping": """#!/bin/sh
echo "STUB ping $*" >>"$HARNESS_DIR/chamadas.log"
exit 0
""",
    "netstat": """#!/bin/sh
echo "STUB netstat $*" >>"$HARNESS_DIR/chamadas.log"
echo "default 10.0.2.2"
exit 0
""",
    "sysenv": """#!/bin/sh
echo "off"
exit 0
""",
}


def build(directory: Path, scenario: str) -> Path:
    (directory / "var/run").mkdir(parents=True)
    (directory / "etc").mkdir(parents=True)
    (directory / "service").mkdir(parents=True)
    (directory / "dev").mkdir(parents=True)
    (directory / "bin").mkdir(parents=True)
    for name in ("rtl8169", "e1000", "rtl8139", "virtio_net", "inet"):
        path = directory / "service" / name
        path.write_text("#!/bin/sh\nexit 0\n")
        path.chmod(0o755)
    (directory / "dev/ip0").write_text("")
    # /proc/pci do MINIX (procfs): "<bus.dev.fn> <classe> <VVVV:DDDD> <nome>"
    # com o ID em MAIUSCULAS (buf_printf "%04X:%04X", fs/procfs/root.c).
    pci = ("0.3.0 2/0/0 8086:100E Ethernet\n"
           "0.4.0 c/3/30 8086:2934 USB\n")
    (directory / "proc-pci").write_text(pci)
    (directory / "etc/inet.conf").write_text("")
    (directory / "etc/girotron-net-pci").write_text(
        "8086:100e e1000\n10ec:8168 rtl8169\n1af4:1000 virtio_net\n")
    (directory / "bin/service").write_text(STUBS["service"])
    (directory / "bin/service").chmod(0o755)
    for name in ("ifconfig", "dhcpd", "add_route", "ping", "netstat", "sysenv"):
        path = directory / "bin" / name
        path.write_text(STUBS[name])
        path.chmod(0o755)

    script = SOURCE.read_text()
    script = script.replace("/var/run/", str(directory) + "/var/run/")
    script = script.replace("/etc/", str(directory) + "/etc/")
    script = script.replace("/service/", str(directory) + "/service/")
    script = script.replace("/dev/ip0", str(directory) + "/dev/ip0")
    script = script.replace("/proc/pci", str(directory) + "/proc-pci")
    script = script.replace("/bin/service", str(directory) + "/bin/service")
    path = directory / "netinit.sh"
    path.write_text(script)
    return path


def main():
    scenario = sys.argv[1] if len(sys.argv) > 1 else "ok"
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        script = build(directory, scenario)
        env = dict(os.environ)
        env["GIROTRON_NET_REQUEST"] = "1"
        env["PATH"] = str(directory / "bin") + ":/usr/bin:/bin"
        env["HARNESS_DIR"] = str(directory)
        env["HARNESS_SCENARIO"] = scenario
        print("== cenario:", scenario, "==")
        try:
            result = subprocess.run(["sh", str(script)], env=env,
                                    timeout=120, capture_output=True,
                                    text=True)
            print("saida do script:", result.returncode)
            if result.stdout.strip():
                print(result.stdout)
            if result.stderr.strip():
                print("stderr:", result.stderr)
        except subprocess.TimeoutExpired as expired:
            print("TIMEOUT (120 s): o script nao terminou")
            if expired.stdout:
                print(expired.stdout.decode("latin-1"))
        status = directory / "var/run/girotron-net.status"
        log = directory / "var/run/girotron-net.log"
        print("--- estado:", status.read_text().strip()
              if status.exists() else "(sem estado)")
        if log.exists():
            print("--- log do netinit ---")
            print(log.read_text())
        calls = directory / "chamadas.log"
        if calls.exists():
            print("--- chamadas aos stubs ---")
            print(calls.read_text())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())