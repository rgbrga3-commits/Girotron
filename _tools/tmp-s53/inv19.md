19. **S53b-S53d (2026-12-25) -- `denied request 53` diagnosticado em QEMU:
    e' o `inet` a bater no `panic`/`assert` do DL_CONF em limbo (mascara sem
    EXIT)**
    - Ensaios: `_tools/tmp-s53-procfsdiag.py` (S53), `_tools/tmp-s53-diag2.py`
      (S53b), `_tools/tmp-s53-diag3.py` (S53c), `_tools/tmp-s53-diag4.py`
      (S53d) + `_tools/tmp-s53/run-qemu*.ps1`; saidas em
      `_tools/tmp-s53/qwin-s53*/ser.txt`. Imagens de ensaio em
      `_tools/downloads/tmp-s53*.img` (a entregavel ficou na S51,
      `24497565...`).
    - **procfs nao serve**: `/service/procfs` morre ao arrancar
      (`init_tree() != OK`, `fs/procfs/main.c`) -> RS devolve 215 e o mount
      falha (`fs_106_29f`). O `printf` do kernel, esse, **chega ao syslog**
      (`/var/log/messages`).
    - **S53c (bisectio)**: `denied` = 1 ja' **antes** de `service down inet`
      (16:07:18 contra 16:07:22) -> nao e' o `derrubar_driver`.
    - **S53d (controlado, sem netinit nem kill)**: so' o driver -> 0 denials;
      com `inet` + `hostaddr` pendurado e **sem matar ninguem** -> `denied`
      passa a 1 ~20 s depois do `DL_CONF ENXIO` (`mnx_eth.c:221-229` deixa o
      porto "em limbo"). Logo nao e' o `kill -KILL` do `hostaddr`.
    - Caminhos que chamam `exit()` nesse estado: `generic/eth.c:1095`
      (`ip_panic("too many restarts")` em `eth_restart_ioctl()`) e
      `mnx_eth.c:310` (`assert(EPF_GOT_ADDR)`); ambos acabam em
      `panic()` -> `_exit(1)` -> `sef_exit` (`lib/libsys/sef.c:245`).
    - **Porque e' negado**: `s_k_call_mask` = `rss_system` + basic calls; so'
      `system NONE;` as tira e so' o `init` o tem no `/etc/system.conf`;
      `USER_PRIV_ID = static_priv_id(INIT_PROC_NR)` (`priv.h:18`, `com.h:73`)
      e' o slot do `init` (mascara 0) -- e' o `priv` que o `do_fork.c:107` da'
      aos filhos de processos privilegiados. Explica porque o S52 (EXIT no
      `system_tab[]`) nao mudou nada.
    - **S54 (proposto, NAO aplicado -- codigo upstream do `inet`)**: guardar o
      `assert`/`eth_restart_ioctl` com `EPF_GOT_ADDR` e tirar o `ip_panic` de
      `generic/eth.c:1095`. Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 19,
      18.
