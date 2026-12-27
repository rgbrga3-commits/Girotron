#!/usr/bin/env python3
"""S61 (2026-12-27): o bcm5762 NUNCA correu no HP -- o `service` saiu com 0.

Sonda do HP (27-12 11:16, imagem S60), /var/run/girotron-net.log:

    a testar /service/bcm5762
    up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 ...
    driver bcm5762: exit=0
    service(bcm5762) disse:
    "/usr/pkg/etc/system.conf.d/bcm5762", line 1: parse error at ''
    /etc/girotron-netinit: cannot create /tmp/girotron-bounded.902: is a directory
    comando: /bin/service up /service/bcm5762 ... exit=0
    driver=bcm5762 anunciou-se (exit=0)
    inet.conf: eth0 bcm5762 0 { default; };
    ...
    DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
    DRIVER-FALHOU driver=bcm5762 (dl falhou, exit=0)

... mas o rasto /var/run/girotron-bcm5762.log ficou VAZIO e o servidor PCI
nao tem ACL do `bcm5762_0` (so' rtl8169_0, e1000_0, rtl8139_0, virtio_net_0):
o driver nao chegou a correr.  O `exit=0` veio de um `bounded` que leu como
status um `/tmp/girotron-bounded.902` que era um DIRECTORIO (`[ -s ]` dava
verdadeiro e o `cat` lia o directorio).

O que esta imagem muda (so' o `etc/girotron-netinit`, GT-S61):
  - `bounded`: um ficheiro de status por chamada (`/tmp/girotron-bounded.$$.N`)
    e so' conta se for um ficheiro REGULAR (`[ -f ]` + `[ -s ]`);
  - `service_falou_no_log`: a saida do `service` com `parse error` /
    `Invalid argument` / `no passwd` / `not found in` / `couldn't get stat` /
    `is a directory` conta como tentativa falhada, mesmo com exit=0 (no driver
    e no inet);
  - `driver_tem_rasto`: o rtl8169 e o bcm5762 tem de ter a marca `anunciado`
    no rasto (`preparar_rasto <cand>` trunca-o antes do `service up`);
  - `service up ... -config /etc/system.conf.d/<cand>`: um `fopen` so' (sem o
    `/usr/pkg/etc/system.conf.d/<label>` que nao existe nesta RAM-root);
  - `derrubar_driver` traz o rasto do candidato derrubado (o proximo trunca-o);
  - o guardiao deixa de dizer "morreu sem trap" quando o estado final ja' esta'
    escrito (o trap falhou no VFS, nao o netinit);
  - `mensagens_rede` traz tambem `out of memory` / `bogus endpoint` /
    `handle_memory` / `anon_pagefault` / `ENOMEM` / `VFS`.

Uso: python tmp-s61-img.py [--build|--final]
"""
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
TMP = TOOLS / "tmp-s61"
TMP.mkdir(exist_ok=True)

NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def build(out):
    py = sys.executable
    rr = str(TOOLS / "Patch-GiroTron-RamRootFile.py")
    mm = str(TOOLS / "Patch-GiroTron-MemoryModule.py")
    if not NETINIT.exists():
        print("FALTA:", NETINIT)
        return 1
    r = [TMP / ("sroot%d.mfs" % i) for i in range(1, 3)]
    if run([py, mm, "--extract", str(BASE), str(r[0])]) != 0:
        return 1
    steps = [
        [py, rr, "--replace", str(r[0]), "etc/girotron-netinit",
         str(NETINIT), str(r[1])],
        [py, mm, "--replace", str(BASE), str(r[1]), str(out)],
    ]
    for step in steps:
        if run(step) != 0:
            return 1
    print("imagem:", out, out.stat().st_size, "bytes")
    return 0


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "--build"
    if mode == "--build":
        return build(TMP / "final-s61.img")
    if mode == "--final":
        bak = BASE.with_suffix(".img.s60-bak")
        if not bak.exists():
            shutil.copy2(BASE, bak)
            print("copia de seguranca:", bak)
        out = TMP / "final-s61.img"
        if build(out) != 0:
            return 1
        shutil.copy2(out, BASE)
        print("entregavel substituida:", BASE)
        return 0
    print("uso: tmp-s61-img.py [--build|--final]")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
