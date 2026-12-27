21. **S55 (2026-12-25) -- sequencia que inicia a interface no HP e o
    responsavel pela lentidao: o filho da sonda de volumes do desktop
    (so' documentacao; nada alterado)**
    - **Sequencia que inicia a interface (HP EliteDesk 705 G1, BIOS 2014,
      Radeon R7; imagem S54F)**: BOOT (menu 1..7; opcao 1 =
      `vesa 1024x768x32` + `girotron_usb_controller=ehci+ohci`) -> kernel
      MINIX non-PAE SMP -> `init` (`/etc/system.conf`, `service init` com
      `system BASIC;  # GT-S54F`) -> `/usr/etc/rc.local start|autoboot`
      (111 078 B, sha256 `8891ae96...` = `minix/releasetools/girotron-15b-rc.local`;
      no interior da imagem: `_tools/tmp-s54/fin_rc`):
      `rc.local started` -> `girotron_prepare_dev_nodes` (MAKEDEV
      `c0d0..c0d3`, `audio`, `mixer`) -> `girotron_boot_usb_probe=no` -> rede
      fora do arranque -> `launch_desktop &` (l. 1046: `/service/fb -dev
      /dev/fb0` -> handoff VBE -> `/usr/bin/girotron --desktop`; em paralelo
      espera de `/var/run/girotron.desktop.ready` e so' depois
      `start_keyboard_services`: `/service/input -dev /dev/kbdmux` +
      `/service/pckbd`) -> `(start_hdc_startup) &` (devmand -> PCI ->
      `at_wini`/`ahci` donos do `/dev/c0d0`, "girotron_hdc nao arranca no
      boot") -> USB "aguardando solicitacao no desktop".
    - **Desktop**: primeiro frame -> `publish_desktop_ready()` (l. 19520) ->
      `/var/run/girotron.desktop.ready` + `GiroTron Desktop: pronto em WxH`;
      filho leitor de entrada reabre `/dev/kbdmux`+`/dev/mousemux`
      (l. 19611); lista MINIX de fontes sem abrir dispositivos (l. 20150);
      `eolite_boot_scan_poll()` (l. 19906) espera entrada viva (ou 90 s) e o
      veredicto do rc (tecto 180 s) -> sonda (filho, `alarm(20)`, so'
      recenseamento de nomes) -> `_exit(0)`.  Montagem FAT/NTFS e espaco livre
      so' ao clique na unidade (`eolite_diag_request`, l. 6500) ou F5
      (`eolite_diag_full`, l. 8961).
    - **Culpado da lentidao a montar e da instabilidade do teclado/rato**: o
      **filho da sonda de volumes do desktop** (`eolite_diag_child()`), o mesmo
      do `SYSTEM: denied request 53` (S54F).  O VFS do MINIX 3.3 e' um servidor
      unico: `opendir("/dev")` (551 nos) + `open()`/`gfat_mount`/`gntfs_mount`/
      `volume_info` a cada `cNdMpK` punha as escritas do desktop (ficheiro e
      `/dev/fb0`) em fila; nas imagens antigas eram 45 x 20 s = 15 min de
      rondas (l. 5047-5053) -> interface a congelar depois de 12-15 frames,
      ciclo a 1 Hz (`iteracoes/s=1`, `loop_lentas=4`) e, no HP, teclado/rato
      mortos quando a sonda corria antes de `/dev/kbdmux`+`/dev/mousemux`
      (l. 19829-19835, 20139-20148).
    - **Nao removida**: pedido do operador foi apenas documentar.  O filho e'
      hoje a unica origem dos `src|` (sem ele o painel «Unidades» do Eolita fica
      so' com RAM-disk e Ambiente de Trabalho e perde-se o censo de `/dev`:
      som/mixer e `usb_disk*`).  Opcoes (1)-(4) registadas em
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 21.3.
    - Nota: a regra de `erros encontrados.md` ainda cita o `rc.local` de
      109 963 B / `10bf8f89...`; a imagem S54F leva 111 078 B / `8891ae96...`
      (regra nao alterada).
