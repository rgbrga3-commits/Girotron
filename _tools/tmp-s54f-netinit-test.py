#!/usr/bin/env python3
"""S54F-netinit (2026-12-25): ensaio do netinit COMPLETO (lista cega, como no
HP) com o /etc/system.conf corrigido (`service init` system NONE -> BASIC).

Usa o bloco do S53c (rc.local) e o netinit instrumentado do S53c
(`/etc/s53c-netinit`: `if [ -r /proc/pci ]` -> `if false` + contagens de
`denied request 53` nos dois `service down`).  Tem de dar:
  * `S53C antes de down inet: ... 0`
  * `S53C depois de down inet: ... 0`
  * `S53C depois de down rtl8169_0: ... 0`
  * e o netinit a acabar em CONFIGURADO (DHCP) como sempre.
"""
import importlib.util
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
TMP = TOOLS / "tmp-s54"
TMP.mkdir(exist_ok=True)
OUT = TOOLS / "downloads/tmp-s54f-netinit.img"


def load(name_file, modname):
    spec = importlib.util.spec_from_file_location(modname, str(TOOLS / name_file))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def main():
    conf = load("tmp-s54f-conf-fix.py", "s54f")
    d3 = load("tmp-s53-diag3.py", "s53d3")
    py = sys.executable
    rr = str(TOOLS / "Patch-GiroTron-RamRootFile.py")
    mm = str(TOOLS / "Patch-GiroTron-MemoryModule.py")
    r = [TMP / ("nroot%d.mfs" % i) for i in range(1, 6)]

    # rc.local do S53c (bloco) e netinit instrumentado
    rc_text = d3.SOURCE_RC.read_text()
    anchor = (
        '    if [ "$girotron_vga_ui" = "yes" ]; then\n'
        '        boot_status "GiroTron: interface reduzida em VGA texto; VBE desativado"\n'
        '    else\n'
        '        launch_desktop &\n'
        '    fi\n'
    )
    index = rc_text.find(anchor) + len(anchor)
    rc = TMP / "rc-s54f-net.local"
    rc.write_bytes((rc_text[:index] + d3.BLOCK + rc_text[index:]).encode("utf-8"))
    netinit = TMP / "s54f-netinit.sh"
    netinit.write_bytes(d3.instrument(d3.SOURCE_NETINIT.read_text()).encode("utf-8"))
    cfg = TMP / "s54f-netcfg"
    cfg.write_bytes(d3.DHCP_CFG.encode("utf-8"))

    steps = [[py, mm, "--extract", str(BASE), str(r[0])],
             [py, rr, "--dump", str(r[0]), "etc/system.conf", str(TMP / "n_sysconf")]]
    for s in steps:
        if run(s) != 0:
            return 1
    text = (TMP / "n_sysconf").read_text()
    if text.count(conf.CONF_OLD) != 1:
        print("FALHA: `system NONE;` do init nao encontrado exactamente 1 vez")
        return 1
    newconf = TMP / "n_system.conf"
    newconf.write_bytes(text.replace(conf.CONF_OLD, conf.CONF_NEW).encode("utf-8"))

    steps = [
        [py, rr, "--replace", str(r[0]), "etc/system.conf", str(newconf), str(r[1])],
        [py, rr, "--replace", str(r[1]), "usr/etc/rc.local", str(rc), str(r[2])],
        [py, rr, "--add", str(r[2]), "etc/s53c-netinit", str(netinit), str(r[3]), "755"],
        [py, rr, "--add", str(r[3]), "etc/s53c-netcfg", str(cfg), str(r[4]), "644"],
        [py, mm, "--replace", str(BASE), str(r[4]), str(OUT)],
    ]
    for s in steps:
        if run(s) != 0:
            return 1
    print("imagem de ensaio:", OUT, OUT.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
