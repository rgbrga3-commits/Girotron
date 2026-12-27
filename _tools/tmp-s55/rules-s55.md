
## Sonda de volumes do desktop (S55, 2026-12-25) -- e' ela o custo do VFS; o que a inicia no HP
- **Sequencia que inicia a interface no HP** (S54F, validada): BOOT (menu 1..7)
  -> kernel MINIX non-PAE SMP -> `init` (`/etc/system.conf`, `service init`
  com `system BASIC;`) -> `/usr/etc/rc.local start|autoboot` (111 078 B, sha256
  `8891ae96...`): `girotron_prepare_dev_nodes` (MAKEDEV) ->
  `girotron_boot_usb_probe=no` -> rede fora do arranque -> `launch_desktop &`
  (`/service/fb -dev /dev/fb0` -> handoff VBE -> `/usr/bin/girotron --desktop`;
  espera de `/var/run/girotron.desktop.ready` -> `start_keyboard_services`:
  `/service/input -dev /dev/kbdmux` + `/service/pckbd`) ->
  `(start_hdc_startup) &` (devmand -> PCI -> `at_wini`/`ahci`, `/dev/c0d0`) ->
  desktop: primeiro frame -> `publish_desktop_ready()` -> filho de entrada
  reabre `/dev/kbdmux`+`/dev/mousemux` -> `eolite_boot_scan_poll()` (espera
  entrada viva ou 90 s + veredicto do rc; tecto 180 s) -> sonda (filho,
  `alarm(20)`, so' nomes) -> `_exit(0)`.
- **Culpado da lentidao a montar e da instabilidade do teclado/rato**: o filho
  da sonda de volumes (`minix/commands/girotron/girotron_desktop.c`,
  `eolite_diag_child()`): `opendir("/dev")` (551 nos) + `open()` +
  `gfat_mount`/`gntfs_mount` + `volume_info` por `cNdMpK` com o VFS do MINIX 3.3
  a ser **um servidor unico** -> escritas do desktop (ficheiro e `/dev/fb0`) em
  fila; ciclo a 1 Hz (`iteracoes/s=1`, `loop_lentas=4`); no HP, teclado/rato
  mortos quando a sonda corria antes de `/dev/kbdmux`+`/dev/mousemux`.
  Nas imagens antigas repetia-se 45 x 20 s = 15 min; hoje e' 1 ronda
  (`EOLITE_DIAG_RETRIES 1`) e a montagem so' acontece no clique na unidade
  (`eolite_diag_request`) ou no F5 (`eolite_diag_full`).
- **Nao remover a sonda sem confirmar**: o filho e' a unica origem das linhas
  `src|` do painel «Unidades» do Eolita (sem ele so' ficam RAM-disk e Ambiente
  de Trabalho) e o censo de `/dev` (som/mixer, `usb_disk*`).  Opcoes (1)-(4)
  em `_tools/S44-DIAGNOSTICO-REDE.md` sec. 21.3 -- perguntar ao operador antes
  de mexer (S55 so' documentou).
