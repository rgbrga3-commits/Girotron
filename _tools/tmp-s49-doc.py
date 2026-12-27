#!/usr/bin/env python3
"""S49 (2026-12-24): notas do S49 no CONTINUAR-PROJETO.md, INVENTARIO e
.clinerules.  Preserva o tipo de fim-de-linha de cada ficheiro."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CJ = ROOT / "CONTINUAR-PROJETO.md"                      # CRLF
INV = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"    # LF
RULES = ROOT / ".clinerules"                            # LF

CJ_TXT = """
---

## S49 (2026-12-24) -- a hipotese do `EXIT` caiu, e o `RCTL.BAM` do e1000
## (o OFFER do DHCP que o dhcpd nunca via -- DHCP FECHOU no laboratorio)

**A hipotese do S48 estava ERRADA**: `SYS_BASIC_CALLS`
(`include/minix/com.h`) **ja' inclui `SYS_EXIT`**, o `service` poe
`RSS_VM_BASIC_CALLS | RSS_SYS_BASIC_CALLS` por omissao e o RS junta as basic
calls a mascara de todo o servico dinamico (`rs/manager.c: edit_slot` ->
`fill_call_mask(basic_kc, ...)`); uma lista `system UMAP IRQCTL DEVIO` nao as
tira (so' `system NONE`).  O `system_tab[]` de `commands/service/parse.c` nao
ter `EXIT` e' cosmetico.  Os scripts `_tools/tmp-s49-service-exit-patch.py` /
`tmp-s49-conf.py` (reconstruir `/bin/service` + `system EXIT;` nos .conf)
foram feitos e **postos de parte** -- a imagem entregavel nao os leva.

**Ensaio passo-a-passo** (`_tools/tmp-s49-netdiag.py`, `etc/s49-diag`,
`_tools/tmp-s49/run-diag3.ps1`): `service down rtl8169_0` ja' NAO gera
`denied request 53` (o S48 resolveu); `service down inet`/`e1000_0` dao rc=3
(ESRCH -- o ramo SEM-IP do netinit ja' os tinha derrubado); o `dhcpd -d2`
**nao recebia pacote nenhum**.  O `/var/log/messages` do ensaio esta' poluido
por `USB transfer failed`/`USBD: URB non-control transfer, failed` (usb_mouse
do QEMU, ~1/s).

**A causa do OFFER (dhcpd)**: o `e1000.c` so' ligava
`E1000_REG_RCTL_MPE`; **`E1000_REG_RCTL_BAM` (bit 15, aceitar broadcast)
esta' definido em `e1000_reg.h` mas nunca era ligado** -- e o DHCP responde
ao DISCOVER com um broadcast (`255.255.255.255:68`): a placa filtra-o antes
do anel de RX (o pcap do QEMU le' antes do filtro -> mostrava 3 OFFER com
checksums validos).  Os drivers Realtek **ligam** `RL_RCR_AB` (`rtl8169.c`
`rl_rec_mode`, `rtl8139.c`) -- por isso o mesmo kernel/dhcpd fechava o DHCP
com o rtl8139 (S44AG) e nao com o e1000.  Correcao em
`_tools/tmp-s49-e1000-bam-patch.py`:
`e1000_reg_set(e, E1000_REG_RCTL, E1000_REG_RCTL_MPE | E1000_REG_RCTL_BAM)`.
**O rtl8169 do HP ja' aceita broadcast** (esta correcao e' so' para o
laboratorio).

**Ensaio S49b (QEMU do Windows `-smp 1`, e1000, `_tools/tmp-s49/qwin-diag4`)**:
`Got a DHCP OFFER from 10.0.2.2` -> `DHCP ACK` -> `Address set to
10.0.2.15/24` -> `estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`
(o `internet=nao` e' so' a prova de conectividade: `ping` nao existe nesta
imagem).  **O DHCP fecha no laboratorio.**

**O `denied request 53` que sobra** (1 por netinit, 2 s): neste ensaio
aconteceu **12 s depois do ENXIO do rtl8169, ainda dentro da janela do
`hostaddr`**, antes de qualquer `service down` -> nao e' dos `down`s; e' o
`inet` (ou um servico dele) a reagir ao DL_CONF falhado.  Em aberto (nao
muda o resultado).

**Entregavel S49**: imagem sha256
`8f59b0b244dbf18662bb059468fde19559bc1d037fb53490c47d165b15af8cc5` (backup
`.img.s49-bak` = `83d8586b...`), `service/e1000` 62 300 B sha
`f8698596a3fec60f2d909e341ddca385eef731155c5899f8b851e41b68c1c679`,
rebuild `_tools/tmp-s49-img.py`, `Verify-GiroTron-Final-Image.sh <img>` = OK,
28 testes OK (o netinit/rtl8169 sao os do S48).  Diario:
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 14.
"""

INV_TXT = """14. **S49 (2026-12-24): a hipotese do `EXIT` caiu e o `RCTL.BAM` do e1000
    (DHCP FECHOU no laboratorio)** -- `SYS_BASIC_CALLS` (`include/minix/com.h`)
    **ja' inclui `SYS_EXIT`** e o RS junta as basic calls a mascara de todo o
    servico dinamico (`rs/manager.c: edit_slot` -> `fill_call_mask(basic_kc,
    ...)`, `RSS_SYS_BASIC_CALLS` por omissao; so' `system NONE` as tira) --
    logo o `system_tab[]` de `commands/service/parse.c` nao ter `EXIT` **nao**
    explica o `denied request 53` (scripts `tmp-s49-service-exit-patch.py` /
    `tmp-s49-conf.py` postos de parte, nao entraram na imagem).  Servicos do
    boot image (`rs/table.c: boot_image_priv_table`): todos `ALL_C` menos
    `init` (`USR_F` -> `no_c`).  Ensaio passo-a-passo (`tmp-s49-netdiag.py`,
    `etc/s49-diag`): `service down rtl8169_0` ja' NAO gera `denied 53` (S48);
    `service down inet`/`e1000_0` -> rc=3 (ESRCH, o netinit ja' os derrubou);
    `dhcpd -d2` nao recebia **nada**; `/var/log/messages` poluido por
    `USB transfer failed`/`USBD: URB non-control transfer, failed`
    (usb_mouse do QEMU).  **Causa do OFFER**: o `e1000.c` so' ligava
    `E1000_REG_RCTL_MPE` -- **`E1000_REG_RCTL_BAM` (bit 15, aceitar
    broadcast) esta' em `e1000_reg.h` mas nunca era ligado**, e o DHCP
    responde com um broadcast `255.255.255.255:68` -> a placa filtra antes do
    RX (o pcap do QEMU le' antes do filtro); os Realtek ligam `RL_RCR_AB`
    (`rtl8169.c` `rl_rec_mode`, `rtl8139.c`) -- por isso o rtl8139 (S44AG)
    fechava e o e1000 nao.  Correcao `tmp-s49-e1000-bam-patch.py`:
    `e1000_reg_set(E1000_REG_RCTL, MPE | BAM)`; `service/e1000` 62 300 B sha
    `f8698596a3fec60f2d909e341ddca385eef731155c5899f8b851e41b68c1c679`; imagem
    sha256 `8f59b0b244dbf18662bb059468fde19559bc1d037fb53490c47d165b15af8cc5`
    (backup `.img.s49-bak` = `83d8586b...`), rebuild `tmp-s49-img.py`,
    `Verify-GiroTron-Final-Image.sh <img>` -> OK.  Ensaio S49b no QEMU do
    Windows (`-smp 1`, e1000, `_tools/tmp-s49/qwin-diag4/ser.txt`): `Got a
    DHCP OFFER from 10.0.2.2` -> `DHCP ACK` -> `Address set to 10.0.2.15/24`
    -> `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao` (o `internet=nao`
    e' so' a prova de conectividade: `ping` nao existe na imagem).  Fica em
    aberto 1 `denied request 53` por netinit (2 s), que neste ensaio
    apareceu 12 s depois do ENXIO do rtl8169, **dentro da janela do
    `hostaddr`** (antes de qualquer `service down`) -> e' o inet a reagir ao
    DL_CONF falhado.  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 14.
"""

RULES_TXT = """
## Rede: `e1000` precisa de `RCTL.BAM` para o DHCP (REGRA, 2026-12-24, S49)
- O `e1000.c` so' ligava `E1000_REG_RCTL_MPE`; **`E1000_REG_RCTL_BAM` (bit
  15 = aceitar broadcast)** esta' em `e1000_reg.h` mas nunca era ligado.  O
  OFFER do DHCP e' um broadcast (`255.255.255.255:68`): sem BAM a placa (e o
  modelo e1000 do QEMU) filtra-o antes do anel de RX -- o pcap mostra o
  OFFER e o `dhcpd` fica em `Broadcast DHCP DISCOVER` / `Nothing more to
  do! Starting over...`.  Correcao: `e1000_reg_set(e, E1000_REG_RCTL,
  E1000_REG_RCTL_MPE | E1000_REG_RCTL_BAM)` (`_tools/tmp-s49-e1000-bam-patch.py`).
- Os drivers Realtek ja' ligam `RL_RCR_AB` (`rtl8169.c` `rl_rec_mode`,
  `rtl8139.c`) -- o HP (rtl8169) nao precisa desta correcao.
- **NAO** repetir a hipotese do `EXIT`: `SYS_BASIC_CALLS` ja' inclui
  `SYS_EXIT` e o RS junta as basic calls a mascara dos servicos dinamicos
  (`rs/manager.c: edit_slot`); o `system_tab[]` sem `EXIT` e' cosmetico.
- Ver `_tools/S44-DIAGNOSTICO-REDE.md` sec. 14.
"""


def append(path, marker, text, crlf):
    data = path.read_bytes()
    if marker.encode("utf-8") in data:
        print(path.name, "ja' tem; nada a fazer")
        return
    add = text
    if crlf:
        add = add.replace("\r\n", "\n").replace("\n", "\r\n")
    b = add.encode("utf-8")
    if crlf and not data.endswith(b"\r\n"):
        b = b"\r\n" + b
    if not crlf and not data.endswith(b"\n"):
        b = b"\n" + b
    path.write_bytes(data + b)
    print(path.name, len(data), "->", path.stat().st_size)


def main():
    append(CJ, "## S49 (2026-12-24)", CJ_TXT, True)
    if INV_TXT:
        append(INV, "14. **S49 (2026-12-24)", INV_TXT, False)
    if RULES_TXT:
        append(RULES, "RCTL.BAM", RULES_TXT, False)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
