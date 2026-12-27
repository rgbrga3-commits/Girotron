#!/usr/bin/env python3
"""S48 (2026-12-24): acrescenta a seccao do S48 ao CONTINUAR-PROJETO.md.

O CONTINUAR-PROJETO.md esta' em CRLF; este script preserva-o (abre em 'rb',
acrescenta bytes com \\r\\n) e nao mexe no resto do ficheiro.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DOC = ROOT / "CONTINUAR-PROJETO.md"

TEXT = """
---

## S48 (2026-12-24) -- o `exit()` dos drivers que o kernel NEGA, o canal
## `/var/log/messages` e o BAR do Realtek 8168

**A descoberta (ensaio S48, QEMU do Windows `-smp 1`, NIC e1000)**:
`/var/log/messages` mostrou, 3 s depois do DL_CONF do e1000,
`SYSTEM: denied request 53 from 163952.` -- **pedido 53 = `SYS_EXIT`**
(`KERNEL_CALL + 53`).  Quem chama e' `libsys/sef.c: sef_exit()` (o `_exit`
dos servicos SEF): `sys_exit()` negado -> imprime `Warning: system service N
couldn't exit` -> **`for(;;) { }` a queimar CPU na prioridade do driver**.
O `service down` do RS (`stop_service` -> SIGTERM) manda o driver para o
`sef_cb_signal_handler` -> `exit()` -> este buraco; o RS so' o mata ~2 s
depois (`rs/request.c`: `r_stop_tm > 2*RS_DELTA_T` -> `crash_service` ->
SIGKILL).  E o `sys_exit` **nunca** pode ser permitido num driver de rede:
`commands/service/parse.c` (`system_tab[]`) **nao tem `EXIT`** (nem um
`system EXIT;` no .conf o ligava) -- defeito do upstream MINIX.  E' esta a
explicacao da queixa "depois do rede o teclado e o rato ficam instaveis":
cada candidato derrubado custa ~2 s de busy-loop, e no HP o netinit derruba
3-4 candidatos.  Segundo achado: o **`printf` dos drivers chega ao
`/var/log/messages`** (etiqueta "minix kernel"): era o canal que faltava para
"ver" o rtl8169 no HP.

**Driver `rtl8169` (`_tools/tmp-s48-rtl8169-patch.py`, compilado no WSL
non-PAE, `service/rtl8169` 70 966 B sha `1601541d...`)**:
(1) diagnostico SEMPRE activo (vid/did/slot, bar0/bar1/irq, modo I/O ou MMIO,
modelo, TCR, MAC, `DL_CONF recebido`, `sem placa (re_seen=0) -> ENXIO`,
`init_hw concluido`); (2) **BAR0/BAR1 em I/O ou MMIO** -- o original fazia
`bar = pci_attr_r32(devind, PCI_BAR) & 0xffffffe0; if (bar < 0x400) panic()`
(assumia BAR0 de portas de I/O; num 8168 o BAR0 pode ser memoria) -- agora
BAR0 bit0=1 -> I/O, BAR0 != 0 -> `vm_map_phys` + ponteiro, BAR0 == 0 ->
BAR1; `port_t` -> `u32_t` (um BAR MMIO nao cabe em 16 bits); (3) SIGTERM sem
`exit()` (reinicia a placa e volta; o RS mata com SIGKILL) -- acaba o
busy-loop.

**netinit S48 (`etc/girotron-netinit` 33 467 B sha `0688a286...`)**:
`mensagens_rede()` (tail+sed do `/var/log/messages`: rtl8169/rtl8139/e1000/
virtio/`denied request`/`couldn't exit`/`RS:`/panic), o `derrubar_driver`
mostra o exit do `service down <driver>_0` e essas mensagens, e o log acaba
com **`RESUMO: rtl8169=nao(up=0) e1000=OK`** + mensagens (a sonda so' mostra
os ultimos 1536 bytes do log, logo o veredicto tem de estar no FIM).

**Entregavel**: imagem sha256
`83d8586bac51b1691a43d1d1fab59198a4141f107c577c337672863fc35d571a` (backup
`.img.s48-bak` = `f5025c74...`), rebuild por `_tools/tmp-s48-img.py`,
`Verify-GiroTron-Final-Image.sh <img>` = OK, **28 testes OK** (novo:
`test_s48_driver_messages_and_candidate_summary`).  Diario completo:
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 13.

**Proximo passo (operador)**: gravar esta imagem, correr `rede`/`inet` no HP e
tirar a sonda (F11).  Na sonda passam a aparecer as linhas
`rtl8169: ... bar0=0x... bar1=0x... irq=...`, `registos em MMIO/I/O ...` (ou
`sem placa ... -> DL_CONF ENXIO`) e uma linha `RESUMO:` no fim do
`girotron-net.log`: com isso se' sabe se o 8168 do HP e' encontrado pelo PCI,
em que BAR, e se o DL_CONF fecha.  No laboratorio continua em aberto o OFFER
do DHCP que o dhcpd nao recebe no QEMU do Windows com `-smp 1`.
"""


def main():
    data = DOC.read_bytes()
    marker = b"## S48 (2026-12-24) -- o `exit()` dos drivers que o kernel NEGA"
    if marker in data:
        print("CONTINUAR-PROJETO.md ja' tem o S48; nada a fazer")
        return 0
    add = TEXT.replace("\n", "\r\n").encode("utf-8")
    if not data.endswith(b"\r\n"):
        add = b"\r\n" + add
    DOC.write_bytes(data + add)
    print("CONTINUAR-PROJETO.md:", len(data), "->", DOC.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
