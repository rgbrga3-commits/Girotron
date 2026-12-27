
## `denied request 53` (S53b-S53d, 2026-12-25): o que ja' esta' medido -- nao repetir
- Nao insistir no **procfs**: nesta imagem `/service/procfs` morre ao arrancar
  (`init_tree() != OK`) -> `service up /service/procfs` = 215 e o
  `mount -t procfs` falha. Usar `/var/log/messages` (o kernel chega ao syslog).
- O `denied 53` **nao** e' do `service down inet` nem do `service down
  <driver>_0` (S53c: contagem ja' a 1 antes) nem do `kill -KILL` do `hostaddr`
  (S53d: sem kill continua a aparecer ~20 s depois do `DL_CONF ENXIO`).
- E' o `inet` a bater em `net/inet/generic/eth.c:1095`
  (`ip_panic("too many restarts")`) ou em `net/inet/mnx_eth.c:310`
  (`assert(EPF_GOT_ADDR)`), com o porto "em limbo" e um `NWIOGETHSTAT`
  pendurado; o `exit()` cai em `sef_exit` -> `sys_exit` negado (sem bit EXIT
  na mascara desse `priv`).
- Qualquer correccao ali mexe em codigo **upstream** do `inet`: perguntar
  primeiro. Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 19.
