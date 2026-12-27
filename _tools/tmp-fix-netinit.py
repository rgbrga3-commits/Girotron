#!/usr/bin/env python3
"""Correccao a pedido no netinit: rslabel=procfs + registo dos exit=.
Substituicao exacta (falha se nao encontrar, para nao editar as cegas)."""
import sys

PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-netinit.sh"
data = open(PATH, "rb").read().decode("utf-8", "replace")

old1 = (
    '    /bin/service -c up /service/procfs >/dev/null 2>&1 || true\n'
    '    /bin/mkdir /proc 2>/dev/null || true\n'
    '    /bin/mount -t procfs none /proc >/dev/null 2>&1 || true\n'
)
new1 = (
    '    # FORMA (diagnostico RS 2026-12-14): sem rslabel o VFS pede um label\n'
    '    # GERADO (fs_106_29f) que o RS nao conhece -> 215 "endpoint is not\n'
    '    # alive". O label real esta em /etc/system.conf ("service procfs"),\n'
    '    # por isso -o rslabel=procfs, como ja funciona para o devman.\n'
    '    # Os exit= ficam no log: 0|16 sucesso, 215 benigno (como no rc.local).\n'
    '    _ps=$(/bin/service -c up /service/procfs 2>&1); _pe=$?\n'
    '    echo "service up /service/procfs exit=$_pe: $_ps"\n'
    '    /bin/mkdir /proc 2>/dev/null || true\n'
    '    if /bin/mount -t procfs -o rslabel=procfs none /proc 2>/tmp/mount-proc.err; then\n'
    '        echo "mount procfs (rslabel=procfs): ok"\n'
    '    else\n'
    '        _me=$?\n'
    '        echo "mount procfs (rslabel=procfs) exit=$_me: $(cat /tmp/mount-proc.err 2>/dev/null)"\n'
    '        echo "ETAPA PROC: a tentar mount sem rslabel (reserva)"\n'
    '        /bin/mount -t procfs none /proc 2>&1 || true\n'
    '    fi\n'
)

old2 = (
    '    if bounded 6 service -c up "/service/$_ns_drv" >/dev/null 2>&1; then\n'
    '        echo "driver=$_ns_drv ativo"\n'
)
new2 = (
    '    _so=$(bounded 6 service -c up "/service/$_ns_drv" 2>&1); _se=$?\n'
    '    case "$_se" in\n'
    '    0|16|215) echo "driver=$_ns_drv ativo (exit=$_se): $_so" ;;\n'
    '    *) echo "driver=$_ns_drv FALHOU (exit=$_se): $_so" ;;\n'
    '    esac\n'
    '    if [ "$_se" -eq 0 ] || [ "$_se" -eq 16 ] || [ "$_se" -eq 215 ]; then\n'
)

n1 = data.count(old1)
n2 = data.count(old2)
print("ocorrencias bloco procfs:", n1)
print("ocorrencias bloco driver:", n2)
if n1 != 1 or n2 != 1:
    raise SystemExit("padrao nao unico/ausente; abortar sem editar")

data = data.replace(old1, new1).replace(old2, new2)
open(PATH, "wb").write(data.encode("utf-8"))
print("netinit corrigido:", PATH)
