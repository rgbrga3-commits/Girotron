#!/usr/bin/env python3
"""S51 (2026-12-25): o netinit repoe o `devmand` se ele tiver morrido.

Contexto (sonda do HP, `x:/sonda-1.md`):

  * `procs` antes do `rede`: `devmand EXECUTANDO pid=62`;
  * 18:45:35, durante o `rede`: `devmand: could not open event file
    /sys/events` -- o MESMO EINVAL do VFS que impede o `inet` de subir
    (GT-S50) -- e o devmand desaparece do `procs`: o teclado/rato USB ficam
    sem gestor;
  * o `devmand` NAO e' um servico do `service`: e' o rc.local que o lanca
    (`/bin/sh /etc/girotron-devmand-run &`, rc.local:1254).  O supervisor faz
    wait(), escreve `/var/run/girotron-devmand.status`
    ("EXECUTANDO pid=N" / "TERMINOU pid=N exit=N") e SAI -- ninguem o repoe.

O que este patch faz (so' no netinit, que e' script nosso e ja' corre depois
do desktop a pedido do operador):

  * `repor_devmand()`: le `/var/run/devmand.pid`; se o pid estiver vivo nao
    faz nada (primeira linha do log: "devmand vivo (pid=N)"); se morreu e o
    `/sys/events` for legivel, relanca `/bin/sh /etc/girotron-devmand-run &`
    UMA vez e espera ate' 4 s por um pid vivo ("devmand reposto (pid=N)");
  * se o `/sys/events` NAO for legivel, nao tenta (o devmand morreria logo a
    seguir no mesmo open) e diz porque: "/sys/events ilegivel (EINVAL do
    VFS?); reposicao adiada";
  * a chamada fica imediatamente antes do 1.o candidato de driver, para o
    log do `rede` mostrar o estado do devmand antes de mexer em drivers.

Idempotente (marca GT-S51).  Corre no WSL (ou no Windows, o ficheiro esta' no
repositorio).  Mantem LF: o /bin/sh do MINIX nao tolera CR.
"""
import shutil
import sys
from pathlib import Path

MARK = "GT-S51"
HERE = Path(__file__).resolve().parent
CANDIDATOS = [
    HERE.parent / "minix/releasetools/girotron-netinit.sh",
    Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix"
         "/minix/releasetools/girotron-netinit.sh"),
]

FUNC = '''# %s: o `devmand` NAO e' um servico do `service` -- e' o rc.local que o
# lanca (`/bin/sh /etc/girotron-devmand-run &`); o supervisor faz wait(),
# escreve /var/run/girotron-devmand.status ("EXECUTANDO pid=N" /
# "TERMINOU pid=N exit=N") e SAI.  Se o devmand morrer (no HP morreu as
# 18:45:35 com `could not open event file /sys/events` -- o mesmo EINVAL do
# VFS que impede o `inet` de subir, GT-S50), ninguem o repoe e o teclado/rato
# USB ficam sem gestor.  Aqui repoe-se UMA vez, e so' se o /sys/events for
# legivel (sem ele o devmand morre no mesmo open e so' se perdia tempo).
repor_devmand()
{
    dv_pid=
    if [ -r /var/run/devmand.pid ]; then
        dv_pid=$(cat /var/run/devmand.pid 2>/dev/null)
    fi
    case "$dv_pid" in ''|*[!0-9]*) dv_pid= ;; esac
    if [ -n "$dv_pid" ] && kill -0 "$dv_pid" 2>/dev/null; then
        echo "devmand vivo (pid=$dv_pid); nada a repor"
        return 0
    fi
    if [ ! -r /etc/girotron-devmand-run ] || [ ! -x /usr/bin/devmand ]; then
        echo "devmand ausente (/etc/girotron-devmand-run ou /usr/bin/devmand); nada a repor"
        return 0
    fi
    if [ ! -r /sys/events ]; then
        echo "devmand morto (pid=${dv_pid:-ausente}) mas /sys/events ilegivel (EINVAL do VFS?); reposicao adiada"
        return 1
    fi
    echo "devmand morto (pid=${dv_pid:-ausente}); a repor (1 tentativa)"
    /bin/sh /etc/girotron-devmand-run >/dev/null 2>&1 &
    dv_i=0
    while [ "$dv_i" -lt 4 ]; do
        sleep 1
        dv_i=$((dv_i + 1))
        dv_pid=
        if [ -r /var/run/devmand.pid ]; then
            dv_pid=$(cat /var/run/devmand.pid 2>/dev/null)
        fi
        case "$dv_pid" in ''|*[!0-9]*) dv_pid= ;; esac
        if [ -n "$dv_pid" ] && kill -0 "$dv_pid" 2>/dev/null; then
            echo "devmand reposto (pid=$dv_pid)"
            net_console "devmand reposto (pid=$dv_pid)"
            return 0
        fi
    done
    echo "devmand NAO reposto ($dv_i s sem pid vivo; ver /var/run/girotron-devmand.status)"
    return 1
}

''' % MARK

CHAMADA = '''# %s: poe o devmand de pe antes de mexer nos drivers (o mesmo EINVAL do VFS
# que derruba o inet tambem o derrubou no HP).
repor_devmand

''' % MARK

EDITS = [
    (
        "funcao repor_devmand antes de tentar_candidato",
        "# GT-S50: os tres passos de um candidato, dizendo QUAL falhou.",
        FUNC + "# GT-S50: os tres passos de um candidato, dizendo QUAL falhou.",
    ),
    (
        "chamada antes do 1.o candidato",
        "# 1a. o candidato conhecido (lembrado da ultima vez ou do inventario PCI).",
        CHAMADA
        + "# 1a. o candidato conhecido (lembrado da ultima vez ou do inventario PCI).",
    ),
]


def main():
    path = None
    for c in CANDIDATOS:
        if c.exists():
            path = c
            break
    if path is None:
        print("FALTA o girotron-netinit.sh")
        return 1
    raw = path.read_bytes()
    if b"\r\n" in raw:
        print("AVISO: %s tinha CRLF; a normalizar para LF" % path)
        raw = raw.replace(b"\r\n", b"\n")
        path.write_bytes(raw)
    text = raw.decode("utf-8")
    if MARK in text:
        print("ja' tem %s: %s" % (MARK, path))
        return 0
    bak = path.with_suffix(path.suffix + ".s50-bak2")
    if not bak.exists():
        shutil.copy2(path, bak)
        print("copia de seguranca:", bak)
    for what, old, new in EDITS:
        n = text.count(old)
        if n != 1:
            print("FALHA %s: esperava 1 ocorrencia, achei %d" % (what, n))
            return 1
        text = text.replace(old, new)
        print("OK", what)
    path.write_bytes(text.replace("\r\n", "\n").encode("utf-8"))
    print("escrito", path, path.stat().st_size, "bytes (LF)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
