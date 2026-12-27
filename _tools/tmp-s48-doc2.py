#!/usr/bin/env python3
"""S48 (2026-12-24): item 13 do INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md (LF)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DOC = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"

TEXT = """13. **S48 (2026-12-24): o `exit()` dos drivers de rede que o kernel NEGA, o
    canal `/var/log/messages` e o BAR do Realtek 8168** -- no ensaio S48
    (QEMU Windows `-smp 1`/e1000) o `/var/log/messages` mostrou
    `SYSTEM: denied request 53 from 163952` 3 s depois do DL_CONF do e1000:
    **pedido 53 = `SYS_EXIT`** (`KERNEL_CALL+53`, `include/minix/com.h`).
    Quem chama e' `libsys/sef.c: sef_exit()` (o `_exit` dos servicos SEF):
    `sys_exit()` negado -> `Warning: system service N couldn't exit` ->
    **`for(;;) { }` a queimar CPU na prioridade do driver**; o `service down`
    do RS (`stop_service` -> SIGTERM -> `sef_cb_signal_handler` -> `exit()`)
    cai neste buraco e o RS so' o mata ~2 s depois (`rs/request.c`:
    `r_stop_tm > 2*RS_DELTA_T` -> `crash_service` -> SIGKILL).  O `sys_exit`
    **nunca** pode ser permitido: `commands/service/parse.c` (`system_tab[]`)
    **nao tem `EXIT`** (defeito do upstream MINIX; um `system EXIT;` no .conf
    da' so' "ignoring unknown call").  -> e' a explicacao da queixa "depois do
    rede o teclado e o rato ficam instaveis" (cada candidato derrubado custa
    ~2 s de busy-loop; no HP sao 3-4).  2.o achado: o `printf` dos drivers
    chega ao `/var/log/messages` (etiqueta "minix kernel").  **rtl8169**
    (`_tools/tmp-s48-rtl8169-patch.py`, WSL non-PAE): diagnostico sempre
    activo (vid/did/bar0/bar1/irq, modo I/O ou MMIO, modelo, MAC, DL_CONF,
    ENXIO), **BAR0/BAR1 em I/O ou MMIO** (o original fazia
    `bar & 0xffffffe0` e `panic` se < 0x400; num 8168 o BAR0 pode ser
    memoria -> `vm_map_phys`), `port_t` -> `u32_t`, e SIGTERM **sem
    `exit()`**.  **netinit**: `mensagens_rede()` (tail+sed do messages),
    `derrubar_driver` mostra o exit do `service down <drv>_0` e as mensagens,
    e o log fecha com `RESUMO: <cand>=OK|nao(up=N)` (a sonda so' mostra os
    ultimos 1536 bytes).  Entregavel: `service/rtl8169` 70 966 B sha
    `1601541d2193b92ff5b3b7372b9bb08448d6d69b2c3696b03e47bae7f8809ada`,
    `etc/girotron-netinit` 33 467 B sha
    `0688a28696a005ceee2c034db3fa39ca106abf5f3e9e7a2500d0937cae79d90e`, imagem
    sha256 `83d8586bac51b1691a43d1d1fab59198a4141f107c577c337672863fc35d571a`
    (backup `.img.s48-bak` = `f5025c74...`), rebuild `_tools/tmp-s48-img.py`,
    `Verify-GiroTron-Final-Image.sh <img>` -> OK, 28 testes OK.  Diario:
    `_tools/S44-DIAGNOSTICO-REDE.md` sec. 13.
"""


def main():
    data = DOC.read_bytes()
    if b"13. **S48 (2026-12-24)" in data:
        print("inventario ja' tem o S48; nada a fazer")
        return 0
    add = TEXT.encode("utf-8")
    if not data.endswith(b"\n"):
        add = b"\n" + add
    DOC.write_bytes(data + add)
    print("inventario:", len(data), "->", DOC.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
