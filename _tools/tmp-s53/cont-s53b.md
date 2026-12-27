
---

## S53b-S53d (2026-12-25) -- o `denied request 53` medido (QEMU): e' o `inet` no `panic`/`assert` do DL_CONF em limbo

- O **procfs nao serve** para isto: `/service/procfs` morre ao arrancar
  (`init_tree() != OK`, `fs/procfs/main.c`), o RS devolve 215 e o
  `mount -t procfs` falha. Mas o `printf` do kernel **chega ao syslog**.
- **S53c**: a contagem de `denied request 53` no `/var/log/messages` ja' e' 1
  **antes** de `service down inet` -> nao e' o `derrubar_driver`.
- **S53d** (sem netinit, sem matar ninguem): so' o driver rtl8169 -> 0
  denials; com `inet` + `hostaddr` pendurado no `NWIOGETHSTAT` -> `denied`
  passa a 1 ~20 s depois do `DL_CONF ENXIO`. Nao e' o `kill` do `hostaddr`.
- Caminhos: `net/inet/generic/eth.c:1095` (`ip_panic("too many restarts")`) e
  `net/inet/mnx_eth.c:310` (`assert(EPF_GOT_ADDR)`), ambos -> `panic` ->
  `_exit(1)` -> `sef_exit` -> `sys_exit` -> NEGADO (o `priv` do `inet` neste
  caminho nao tem a bit do `SYS_EXIT`; so' o `init` tem `system NONE;` e
  `USER_PRIV_ID = static_priv_id(INIT_PROC_NR)`).
- **Proximo (S54, precisa de confirmacao: e' codigo upstream do `inet`)**:
  - `mnx_eth.c:310`: so' chamar `eth_restart_ioctl()` se `EPF_GOT_ADDR`;
  - `generic/eth.c:1095`: sem `ip_panic`, so' um aviso;
  - reconstruir `inet`, meter no `/service/inet` da entregavel, repetir o ensaio
    S53d (tem de dar `denied=0`) e o netinit completo na QEMU.
- Ensaios e saidas: `_tools/tmp-s53*/`, `_tools/tmp-s53/qwin-s53*/ser.txt`.
  Entregavel inalterada: S51 `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`.
