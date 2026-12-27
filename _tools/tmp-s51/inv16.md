16. **S51 (2026-12-25) -- `devmand` reposto pelo netinit + `inet` sem
    `sef_exit` no SIGTERM (os dois pontos abertos do S50)**
    - `etc/girotron-netinit` 38 992 B sha `611142f5...`
      (`_tools/tmp-s51-netinit-patch.py`, GT-S51): `repor_devmand()` antes do
      1.o candidato -- o `devmand` **nao** e' um `service` (e' o `rc.local`
      que lanca `/etc/girotron-devmand-run`, que faz wait e sai): pid vivo ->
      `devmand vivo (pid=N)`; morto e `/sys/events` legivel -> relanca UMA vez
      (`devmand reposto (pid=N)`); `/sys/events` ilegivel -> `reposicao
      adiada`.
    - `service/inet` 463 804 B sha `7ddca08b...`
      (`_tools/tmp-s51-inet-patch.py`, GT-S51; rebuild no WSL em `net/inet`,
      objdir `/root/obj.i386-nonpae/minix/net/inet/inet`):
      `sef_setcb_signal_handler(inet_cb_signal_handler)` -- o SIGTERM do
      `service down inet` deixou de cair no handler por omissao do SEF
      (`sef_cb_signal_handler_term` -> `sef_exit(1)` -> `sys_exit` negado ->
      `for(;;)`).
    - **Imagem entregavel** sha256
      `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`
      (396 361 728 B), `_tools/tmp-s51-img.py`; backup `.img.s51-bak` =
      `6d660e02...` (S50).  `Verify-GiroTron-Final-Image.sh` = OK; **123
      testes OK** no WSL (4 novos do S51 em `test_girotron_netinit.py`).
    - Laboratorio (`_tools/tmp-s51/qwin-s51/ser.txt`): `devmand vivo (pid=62);
      nada a repor` -> `RESUMO: rtl8169=nao(dl=0) e1000=OK` -> DHCP ->
      `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`.  Arranque:
      `_tools/tmp-s51/qwin-boot/shot.png`.
    - O `denied request 53` **continua** (`from 163916`): nao era so' o
      SIGTERM do inet.  Ver item 17.
17. **S52 (2026-12-25) -- RECUSADO: `system EXIT;` nos .conf + `/bin/service`
    com `EXIT` no `system_tab[]`**
    - Achado: o `/bin/service` da imagem **nao** conhecia o nome `EXIT`
      (`service: warning: do_system: ignoring unknown call 'EXIT'`) -- o
      patch S49 ao `parse.c` e os `.conf` gerados em `_tools/tmp-s49/` nunca
      entraram na imagem.
    - Ensaio (`_tools/tmp-s52-conf.py`, `_tools/tmp-s52-img.py`; imagem
      `d0dc0789...`, serial `_tools/tmp-s52/qwin-s52b/ser.txt`): sem avisos,
      mas o `denied request 53` manteve-se (`from 163890`).  Logo nao e' a
      mascara de rtl8169/e1000/rtl8139/virtio_net/inet.
    - **Revertido**: a entregavel voltou a S51 (`24497565...`); os scripts
      ficam.  Falta identificar o processo: o procfs da' o endpoint
      (`fs/procfs/pid.c:99`); so' o kernel (`kernel/system.c:112`) o pode
      imprimir com o nome.
