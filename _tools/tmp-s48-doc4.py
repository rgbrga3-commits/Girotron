#!/usr/bin/env python3
"""S48 (2026-12-24): nota do ensaio S48b no CONTINUAR-PROJETO.md (CRLF)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DOC = ROOT / "CONTINUAR-PROJETO.md"

TEXT = """
**Ensaio S48b (QEMU do Windows, `-smp 1`, NIC e1000, `_tools/tmp-s48/run-diag2.ps1`,
serial em `_tools/tmp-s48/qwin-diag2b/ser.txt`)**: o netinit S48 mostra no
proprio log o que o driver disse --
`mensagens depois de derrubar rtl8169:` / `Dec 24 17:53:33 minix kernel:
rtl8169: DL_CONF recebido` / `rtl8169#0: sem placa (re_seen=0) -> DL_CONF
ENXIO` -- e termina com `RESUMO: rtl8169=nao(up=0) e1000=OK`; o e1000 e'
validado (`hostaddr respondeu (52:54:00:12:34:56)`), o `derrubar rtl8169:
service down rtl8169_0 exit=0` aparece no log, o `devmand` fica
`EXECUTANDO pid=62` antes e depois, e o `SYSTEM: denied request 53` continua
a aparecer **uma vez, 2 s depois do `service down` e de outro processo (slot
65)** -- o rtl8169 novo ja' nao chama `exit()`: falta identificar qual outro
servico SEF do caminho ainda cai no `sef_exit()` (ver
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 13.5; o `inet` nao tem handler de
SIGTERM -- o handler por omissao e' `sef_cb_signal_handler_null`).  O DHCP no
laboratorio continua em aberto (3 DISCOVER, sem OFFER aceite).
"""


def main():
    data = DOC.read_bytes()
    if b"Ensaio S48b" in data:
        print("CONTINUAR-PROJETO.md ja' tem o S48b; nada a fazer")
        return 0
    add = TEXT.replace("\n", "\r\n").encode("utf-8")
    if not data.endswith(b"\r\n"):
        add = b"\r\n" + add
    DOC.write_bytes(data + add)
    print("CONTINUAR-PROJETO.md:", len(data), "->", DOC.stat().st_size)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
