#!/usr/bin/env python3
"""S48 (2026-12-24): regra nova no .clinerules (o exit() negado + messages)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DOC = ROOT / ".clinerules"

TEXT = """
## Rede: o `exit()` de um servico SEF e' NEGADO pelo kernel (REGRA DURA, 2026-12-24)
- **Nunca** chamar `exit()`/`_exit()` num `sef_cb_signal_handler()` de um
  driver/servico SEF.  O `_exit` de um servico e' `libsys/sef.c: sef_exit()`
  -> `sys_exit()` (pedido **53** = `SYS_EXIT`, `KERNEL_CALL+53`), e o kernel
  NEGA (ECALLDENIED): `commands/service/parse.c` (`system_tab[]`) nem sequer
  tem `EXIT`, logo um `system EXIT;` no `/etc/system.conf.d/<x>` nao liga o
  bit.  O `sef_exit()` imprime `Warning: system service N couldn't exit` e
  fica em **`for(;;) { }` a queimar CPU na prioridade do driver**; o RS so' o
  mata ~2 s depois (`rs/request.c`: `r_stop_tm > 2*RS_DELTA_T` ->
  `crash_service` -> SIGKILL).  No `service down` de um driver de rede isso
  e' ~2 s de sistema parado por candidato (a queixa "depois do rede o teclado
  e o rato ficam instaveis").
- O `printf` dos drivers de rede chega ao **`/var/log/messages`** (etiqueta
  "minix kernel"): e' o canal para diagnosticar drivers ("e1000#0: ...",
  "rtl8169: ...").  O netinit le-o em `mensagens_rede()` e o
  `derrubar_driver` mostra o exit do `service down` + essas linhas; o log
  acaba com `RESUMO: <cand>=OK|nao(up=N)` (a sonda so' ve' 1536 bytes).
- `rtl8169`: o BAR de registos pode ser **MMIO** (HP 8168) -- o driver agora
  aceita BAR0/BAR1 em I/O ou MMIO (`vm_map_phys`) e imprime bar0/bar1/irq e o
  modo; ver `_tools/tmp-s48-rtl8169-patch.py` (idempotente, marca GT-S48).
- Ver `_tools/S44-DIAGNOSTICO-REDE.md` sec. 13.
"""


def main():
    data = DOC.read_bytes()
    if b"o `exit()` de um servico SEF e' NEGADO" in data:
        print(".clinerules ja' tem o S48; nada a fazer")
        return 0
    add = TEXT.encode("utf-8")
    if not data.endswith(b"\n"):
        add = b"\n" + add
    DOC.write_bytes(data + add)
    print(".clinerules:", len(data), "->", DOC.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
