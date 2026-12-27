
---

## S54F (2026-12-25) -- `SYSTEM: denied request 53` RESOLVIDO (1 linha no `/etc/system.conf`)

- Culpado (medido, S53b-S54e): o **filho da sonda de volumes do desktop**
  (`minix/commands/girotron/girotron_desktop.c`: `eolite_diag_start()` ->
  `fork()` -> `eolite_diag_child()` -> `_exit(0)`), que herda o `priv` do
  `init` (`USER_PRIV_ID`) porque o `/usr/bin/girotron` e' arrancado pelo
  `rc.local` e liga o `libsys` (`_exit` = `sef_exit`).  O `service init` do
  `/etc/system.conf` tinha `system NONE;` -> mascara de kernel calls 0 ->
  `sys_exit` NEGADO -> `denied 53` + `for(;;)`.
- **Correccao**: `service init`: `system NONE;` -> `system BASIC;`
  (`_tools/tmp-s54f-conf-fix.py`, GT-S54F).  Sem codigo novo.
- Verificado em QEMU: ensaio controlado `denied=0` em t1..t20
  (`tmp-s53/qwin-s54f/ser.txt`) e netinit completo pela lista cega com 0
  denials e `CONFIGURADO ip=10.0.2.15 driver=e1000`
  (`tmp-s53/qwin-s54fnet/ser.txt`).
- **Entregavel S54F**: sha256
  `75d63ed59f2031fa35f89d77106d601c2f8f981cdf6b2e925ac7a396bf1b8e7b`
  (S51 em `.img.s53-bak`).  `inet`/`rtl8169` inalterados (o GT-S54 do `inet`
  foi tentado e revertido: `service/inet` volta a `7ddca08b...`).
- Regra nova: nao tirar o `system BASIC;` do `service init`; o `system NONE;`
  atinge toda a arvore do `init` (sh, rc.local, desktop e filhos, devmand).
