#!/usr/bin/env python3
"""S54 (2026-12-25): o `inet` deixa de fazer panic/assert com o DL_CONF em
limbo (era daqui o `SYSTEM: denied request 53`).

Medido nos ensaios S53b-S53d (ver _tools/S44-DIAGNOSTICO-REDE.md sec. 19):
com um driver sem placa (rtl8169 -> DL_CONF ENXIO) o porto fica "em limbo"
(`net/inet/mnx_eth.c:221-229`: `if (r < 0) { ip_warning(...); return; }`) e o
`EPF_GOT_ADDR` nunca e' posto.  Um cliente com `NWIOGETHSTAT` pendurado (o
`hostaddr` do `dl_conf_probe`) leva o inet a:

  - `generic/eth.c:1095` (`eth_restart_ioctl`):
      `{ static int count; if (++count > 5) ip_panic(("too many restarts")); }`
  - `mnx_eth.c:310` (fim do estado `OEPS_GETSTAT`):
      `assert(loc_port->etp_flags & EPF_GOT_ADDR); eth_restart_ioctl(loc_port);`

e ambos acabam em `panic()`/`abort()` -> `_exit(1)` -> `sef_exit` ->
`sys_exit` -> o kernel NEGA (a mascara desse `priv` nao tem a bit do
`SYS_EXIT`) -> `for(;;) {}` ate' ao SIGKILL (o S53d mostrou o denied ~20 s
depois do ENXIO, sem netinit e sem ninguem a matar o hostaddr).

Correccao minima (so' o que rebenta):
  1. `mnx_eth.c`: so' terminar o ioctl se o porto tiver endereco;
  2. `generic/eth.c`: sem `ip_panic` -- o contador fica so' como aviso.

Idempotente (marca GT-S54).  Corre no WSL com python3; depois:
  cd /root/minix-nonpae-fix-ps2/minix/net/inet && /root/obj.i386-nonpae/nbmake-i386
"""
import shutil
import sys
from pathlib import Path

MARK = "GT-S54"
BASE = Path("/root/minix-nonpae-fix-ps2/minix/net/inet")
MNX = BASE / "mnx_eth.c"
ETH = BASE / "generic/eth.c"

MNX_OLD = (
    "\t\t/* Finish ioctl */\n"
    "\t\tassert(loc_port->etp_flags & EPF_GOT_ADDR);\n"
    "\t\teth_restart_ioctl(loc_port);\n"
)

MNX_NEW = (
    "\t\t/* Finish ioctl */\n"
    "\t\t/*\n"
    "\t\t * %s: com o DL_CONF em ENXIO o porto fica em limbo\n"
    "\t\t * (`mnx_eth.c`: `if (r < 0) { ip_warning(); return; }`) e o\n"
    "\t\t * EPF_GOT_ADDR nunca e' posto.  O assert que aqui estava\n"
    "\t\t * rebentava (-> panic -> _exit -> sef_exit -> sys_exit NEGADO:\n"
    "\t\t * \"SYSTEM: denied request 53\" + `for(;;)` na prioridade do\n"
    "\t\t * inet).  Sem endereco nao ha ioctl para terminar: o cliente\n"
    "\t\t * (hostaddr) morre no tecto de quem o lancou e o netinit\n"
    "\t\t * derruba o inet a seguir.\n"
    "\t\t */\n"
    "\t\tif (loc_port->etp_flags & EPF_GOT_ADDR)\n"
    "\t\t\teth_restart_ioctl(loc_port);\n" % MARK
)

ETH_OLD = (
    "\n"
    " { static int count; if (++count > 5) ip_panic((\"too many restarts\")); }\n"
)

ETH_NEW = (
    "\n"
    "\t{\n"
    "\t\t/*\n"
    "\t\t * %s: era `ip_panic((\"too many restarts\"))`.  Com um driver\n"
    "\t\t * sem placa o inet fica em limbo e o 6.o restart caia em\n"
    "\t\t * panic() -> _exit(1) -> sef_exit -> sys_exit NEGADO ->\n"
    "\t\t * \"SYSTEM: denied request 53\" + `for(;;) {}`.  O contador\n"
    "\t\t * fica so' como aviso (uma vez).\n"
    "\t\t */\n"
    "\t\tstatic int count;\n"
    "\n"
    "\t\tif (++count > 5 && count == 6)\n"
    "\t\t\tprintf(\"eth_restart_ioctl: >5 reinicios sem endereco \"\n"
    "\t\t\t    \"(%s: sem panic)\\n\");\n"
    "\t}\n" % (MARK, MARK)
)

PATCHES = [
    (MNX, "mnx_eth.c: sem assert/eth_restart_ioctl sem EPF_GOT_ADDR", MNX_OLD, MNX_NEW),
    (ETH, "generic/eth.c: sem ip_panic('too many restarts')", ETH_OLD, ETH_NEW),
]


def main():
    for path, what, old, new in PATCHES:
        if not path.exists():
            print("FALTA", path)
            return 1
        text = path.read_text()
        if MARK in text:
            print("ja' tem %s: %s" % (MARK, path))
            continue
        bak = path.with_suffix(path.suffix + ".orig-s54")
        if not bak.exists():
            shutil.copy2(path, bak)
            print("copia de seguranca:", bak)
        n = text.count(old)
        if n != 1:
            print("FALHA %s: esperava 1 ocorrencia, achei %d" % (what, n))
            return 1
        path.write_text(text.replace(old, new))
        print("OK", what, "->", path, path.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
