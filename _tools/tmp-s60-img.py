#!/usr/bin/env python3
"""S60 (2026-12-27): a rede do HP ficava presa em "A-LIGAR driver bcm5762 (2/5)".

Sonda do HP (27-12 09:19, imagem S59), /var/run/girotron-net.log:

    up bcm5762: /bin/service up /service/bcm5762 ... exit=1
    service: fatal error: no passwd file entry for 'service'
    up bcm5762: 2.a tentativa com -c (RSS_COPY) -> exit=0
    driver=bcm5762 anunciou-se (exit=0)
    inet.conf: eth0 bcm5762 0 { default; };
    /etc/girotron-netinit: cannot create /tmp/girotron-bounded.829: error 22
    INET-TENTATIVA 1/3 falhou (exit=125) com bcm5762
    INET-TENTATIVA 2/3 falhou (exit=1) com bcm5762
    INET-TENTATIVA 3/3 falhou (exit=1) com bcm5762
    INET-FALHOU: o inet nao subiu com bcm5762 (3 tentativas, exit=1)
    candidato bcm5762: o inet falhou (tentativa 1/2); repetir
    derrubar bcm5762: service down bcm5762_0 exit=0      <- FIM do log (09:17:29)

e o `rasto do driver bcm5762` SEM um unico `DL_CONF recebido` (o inet nunca
subiu, logo o DL_CONF nunca saiu), o `sh` do netinit (pid 829) FORA do `procs`
do vigia (39 processos, sem 829) e o estado preso em "A-LIGAR driver bcm5762
(2/5)" -- o /var/run/girotron-net.lock ficou para tras e o net_activate() do
desktop recusa todos os `rede` seguintes.

O que esta imagem muda (so' o `etc/girotron-netinit`, GT-S60):
  - filho guardiao: se o netinit morrer sem trap, tira o lock, o pid e publica
    "A-LIGAR? netinit (pid N) morreu sem terminar; ver ..." (o operador volta
    a poder correr `rede`);
  - `try_driver` passa a 4 tentativas de `service up` (1.a sem `-c`);
  - `inet_apontar` passa a 6 tentativas com 2 s entre elas e aceita o 16 de um
    inet que ele proprio subiu (`inet_nosso`);
  - `mensagens_rede` traz tambem as linhas `pagefault`/`VM: `/`sem memoria`/
    `getpwnam`/`Invalid argument` (o EINVAL do VFS/VM que causou tudo isto).

Uso: python tmp-s60-img.py [--build|--final]
"""
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
TMP = TOOLS / "tmp-s60"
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
        return build(TMP / "final-s60.img")
    if mode == "--final":
        bak = BASE.with_suffix(".img.s59-bak")
        if not bak.exists():
            shutil.copy2(BASE, bak)
            print("copia de seguranca:", bak)
        out = TMP / "final-s60.img"
        if build(out) != 0:
            return 1
        shutil.copy2(out, BASE)
        print("entregavel substituida:", BASE)
        return 0
    print("uso: tmp-s60-img.py [--build|--final]")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
