20. **S54F (2026-12-25) -- `SYSTEM: denied request 53` resolvido: `service
    init` tinha `system NONE;` no `/etc/system.conf` (1 linha, sem codigo)**
    - Culpado: o filho da *sonda de volumes* do desktop
      (`minix/commands/girotron/girotron_desktop.c`: `eolite_diag_start()` ->
      `fork()` -> `eolite_diag_child()` -> `_exit(0)`).  O
      `/usr/bin/girotron` e' ligado com o `libsys` (`_exit` = `sef_exit`) e
      arrancado pelo `rc.local` -> herda o `priv` do `init`
      (`USER_PRIV_ID`), que por `system NONE;` tinha mascara de kernel calls 0
      -> `sys_exit` NEGADO -> `denied request 53` + `for(;;)`.
    - Correccao: `_tools/tmp-s54f-conf-fix.py` (marca GT-S54F) muda
      `service init` para `system BASIC;`.  Ensaios: `tmp-s54f-test.img`
      (controlado, `denied=0` t1..t20) e `tmp-s54f-netinit.img` (netinit
      completo pela lista cega: 0 denials, `CONFIGURADO ip=10.0.2.15
      driver=e1000`).  Saidas em `_tools/tmp-s53/qwin-s54f/ser.txt` e
      `_tools/tmp-s53/qwin-s54fnet/ser.txt`.
    - **Entregavel S54F**:
      `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
      `75d63ed59f2031fa35f89d77106d601c2f8f981cdf6b2e925ac7a396bf1b8e7b`
      (S51 em `.img.s53-bak`).  Dentro da imagem: `service/inet` = S51
      (`7ddca08b...`), `service/rtl8169` = S48 (`1601541d...`), `rc.local` do
      repo, `system.conf` com `system BASIC;` no `init`.
    - Tentado e **revertido** (nao era a causa): S54 `inet` sem
      `assert(EPF_GOT_ADDR)`/`ip_panic("too many restarts")`
      (`_tools/tmp-s54-inet-panic-patch.py`, marca GT-S54) e os diagnosticos
      GT-S54D/GT-S54E (logs em `_tools/tmp-s54/`).  Diario:
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 19 e 20.
