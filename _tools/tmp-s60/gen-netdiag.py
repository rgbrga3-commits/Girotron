#!/usr/bin/env python3
"""Gera o _tools/tmp-s60-netdiag.py a partir do do S59 (uma so' vez)."""
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
src = (TOOLS / "tmp-s59-netdiag.py").read_text()
src = src.replace("tmp-s59/final-s59.img", "tmp-s60/final-s60.img")
src = src.replace("tmp-s59-netdiag", "tmp-s60-netdiag")
src = src.replace("tmp-s59", "tmp-s60")
src = src.replace("S59", "S60").replace("s59", "s60")
src = src.replace(
    "S60 (2026-12-26): imagem de ENSAIO (diagnostico no rc.local) sobre a S60.\n\n"
    "Igual ao ensaio S58 (tmp-s58-netdiag.py): espera pelo desktop, corre o\n"
    "netinit ao +90 s e despeja tudo no serial, agora com o rasto do bcm5762.",
    "S60 (2026-12-27): imagem de ENSAIO (diagnostico no rc.local) sobre a S60.\n\n"
    "Igual ao ensaio S59 (tmp-s59-netdiag.py): espera pelo desktop, corre o\n"
    "netinit ao +90 s e despeja tudo no serial.  O que se prova aqui e' que o\n"
    "netinit novo (tentativas + guardiao + filtro do EINVAL) continua a dar\n"
    "rede no QEMU (e1000 -> DHCP -> internet).  NAO toca na imagem entregavel.")
(TOOLS / "tmp-s60-netdiag.py").write_text(src)
print("gerado:", TOOLS / "tmp-s60-netdiag.py")
