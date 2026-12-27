
## `service init` no `/etc/system.conf` (S54F, 2026-12-25) -- NAO voltar a `system NONE;`
- O `priv` do `init` e' o `USER_PRIV_ID` (`priv.h:18`, `com.h:73`) e e' o que
  herdam os filhos do `init`: `sh`, `rc.local`, `/usr/bin/girotron` (desktop) e
  os filhos do desktop, `devmand`.  Com `system NONE;` a mascara de kernel
  calls fica 0 e qualquer `exit()`/`_exit()` de um servico SEF (ligado ao
  `libsys`: `_exit` = `sef_exit`) nessa arvore da'
  `SYSTEM: denied request 53` + `for(;;) {}` (foi o filho da sonda de volumes
  do desktop, `eolite_diag_child()`, S54F).
- A imagem entregavel S54F (`75d63ed5...`) tem `service init { ... system
  BASIC; }`.  Se um dia se reconstruir o `/etc/system.conf` do zero, manter
  `BASIC`.
- Nao "arranjar" isto no `/bin/service` (`system_tab[]`, S52) nem no `inet`
  (S54, tentado e revertido): a causa e' o `system.conf`.
