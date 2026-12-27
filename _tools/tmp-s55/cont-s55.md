
---

## S55 (2026-12-25) -- sequencia que inicia a interface no HP + o culpado da lentidao (so' documentacao)

- **Nada alterado** (codigo, binarios e imagem): entregavel continua a S54F
  (`75d63ed59f2031fa35f89d77106d601c2f8f981cdf6b2e925ac7a396bf1b8e7b`).
- **Sequencia validada no HP EliteDesk 705 G1 (BIOS 2014, Radeon R7)**:
  1. BOOT (menu 1..7; opcao 1 = `vesa 1024x768x32` +
     `girotron_usb_controller=ehci+ohci`; USB sempre `ohci` sem
     `girotron_usb_legacy`);
  2. kernel MINIX non-PAE SMP -> `init` (`/etc/system.conf`, `service init`
     com `system BASIC;  # GT-S54F`);
  3. `/usr/etc/rc.local start|autoboot` (imagem: 111 078 B,
     sha256 `8891ae96...`, o do repositorio): `rc.local started` ->
     `girotron_prepare_dev_nodes` (MAKEDEV `c0d0..c0d3`, `audio`, `mixer`) ->
     `girotron_boot_usb_probe=no` -> rede fora do arranque -> `launch_desktop &`
     (`/service/fb -dev /dev/fb0`, handoff VBE, `/usr/bin/girotron --desktop`;
     em paralelo espera de `/var/run/girotron.desktop.ready` e so' depois
     `/service/input -dev /dev/kbdmux` + `/service/pckbd`) ->
     `(start_hdc_startup) &` (devmand -> PCI -> `at_wini`/`ahci` donos do
     `/dev/c0d0`; `girotron_hdc` nao arranca no boot) -> USB aguardando
     solicitacao no desktop;
  4. desktop: primeiro frame -> `publish_desktop_ready()` ->
     `/var/run/girotron.desktop.ready` + `GiroTron Desktop: pronto em WxH` ->
     filho de entrada reabre `/dev/kbdmux`+`/dev/mousemux` -> lista MINIX
     (RAM-disk, /desktop) sem abrir dispositivos -> `eolite_boot_scan_poll()`
     espera entrada viva (ou 90 s) + veredicto do rc (tecto 180 s) -> sonda
     (filho, `alarm(20)`, so' nomes) -> `_exit(0)`.
- **Responsavel pela lentidao a montar e pela instabilidade do teclado/rato**:
  o **filho da sonda de volumes do desktop** (`eolite_diag_child()`, o mesmo do
  `denied request 53` de S54F).  VFS = servidor unico; `opendir("/dev")` (551
  nos) + `open`/`gfat_mount`/`gntfs_mount`/`volume_info` por `cNdMpK` punha o
  framebuffer e os ficheiros do desktop em fila; nas imagens antigas 45 x 20 s =
  15 min de rondas -> interface congelada apos 12-15 frames, ciclo a 1 Hz
  (`iteracoes/s=1`, `loop_lentas=4`) e teclado/rato mortos no HP.
- **Sonda mantida** (pedido: apenas documentar): e' a unica origem dos `src|`
  do painel «Unidades» do Eolita.  Opcoes de remocao registadas em
  `_tools/S44-DIAGNOSTICO-REDE.md` sec. 21.
