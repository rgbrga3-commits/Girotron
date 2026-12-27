# Sequencia de arranque que inicia a interface no HP EliteDesk 705 G1 (S55, 2026-12-25)

Documento de consulta rapida.  **So' documentacao**: nesta ronda (S55) nenhum
ficheiro de codigo, binario ou imagem foi alterado.

- Maquina: **HP EliteDesk 705 G1, BIOS de 2014, GPU Radeon R7**.
- Imagem validada: **S57** (S55/S56/S57 actualizam este documento nas
  secoes 2b e 2c) --
  `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`,
  sha256 `2130278cff60cf26e80c88d6fd549e3130ce4ee71145d014225925fb9ed51e52`
  (S56 arquivada em `.img.s56-bak`).
- Diario completo: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 21 (S55), 22 (S56)
  e 23 (S57); inventario: `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` item 23;
  cronologia: `CONTINUAR-PROJETO.md` S57.

## 1. Sequencia (com o marcador que prova cada passo)

Registos a ler: `/var/run/girotron-boot.log`, `/var/run/girotron-desktop.log`,
`/var/run/girotron-*.status` (input, pckbd, pci, at-wini, hdc-boot, usb).

| # | Passo | Onde | Marcador |
|---|-------|------|----------|
| 1 | Monitor de arranque (BOOT), menu 1..7; opcao 1 (por omissao) = `vesa 1024x768x32` + `girotron_usb_controller=ehci+ohci` (divergencia: a regra de `erros encontrados.md` diz `ohci` sem `girotron_usb_legacy` na entrada 1 -- confirmar no `BOOT`) | `BOOT` (inventario sec. 8.25) | menu + `Loading /mod01.ds` |
| 2 | Kernel MINIX non-PAE SMP -> `init` | `KERNEL` | `MINIX` no ecra/serial |
| 3 | Servicos do `/etc/system.conf`; `service init` com `system BASIC;  # GT-S54F` | `etc/system.conf` | -- |
| 4 | `/usr/etc/rc.local start\|autoboot` (na imagem: 111 078 B, sha256 `8891ae96...` = `minix/releasetools/girotron-15b-rc.local`) | `usr/etc/rc.local` | `GiroTron: rc.local started`, `VBE handoff=...` |
| 5 | Nos de bloco (MAKEDEV: `c0d0..c0d3`, `audio`, `mixer`) | rc.local l. 637 | `GiroTron: nos de bloco preparados (MAKEDEV)` |
| 6 | Varrimento USB do arranque desligado; rede fora do arranque | rc.local l. 1037-1040 / 976 | `varrimento USB do arranque: no (pendrive a pedido: F5 no Eolita)`, `rede a pedido` |
| 7 | `launch_desktop &`: `/service/fb -dev /dev/fb0` -> handoff do VBE -> `/usr/bin/girotron --desktop` | rc.local l. 1046 / 269 / 278 / 334 | `framebuffer service requested`, `VBE em accao`, `launching desktop` |
| 8 | Em paralelo: espera de `/var/run/girotron.desktop.ready` -> entrada | rc.local l. 160-177 / 596 | `first framebuffer frame; starting input`, `entrada kbdmux=presente mousemux=presente` |
| 9 | `(start_hdc_startup) &`: `devmand` -> PCI (`init_complete=0`) -> `at_wini`/`ahci` donos do `/dev/c0d0`; `girotron_hdc` nao arranca no boot | rc.local l. 2217 / 2205 | `PCI inicializado (init_complete=0)`, `drivers de disco ativos; girotron_hdc nao arranca no boot` |
| 10 | USB: aguardando solicitacao no desktop | rc.local l. 1077-1079 | `USB desativado; aguardando solicitacao` |
| 11 | Desktop: primeiro frame -> `publish_desktop_ready()` | `girotron_desktop.c` l. 19520 | `/var/run/girotron.desktop.ready` + `GiroTron Desktop: pronto em WxH` |
| 12 | Filho leitor de entrada reabre `/dev/kbdmux` e `/dev/mousemux` | l. 19611-19624 | teclado/rato a responder |
| 13 | Lista MINIX de fontes (RAM-disk, /desktop) sem abrir dispositivos | l. 20150-20153 | -- |
| 14 | Sonda de volumes (filho): `eolite_boot_scan_poll()` espera entrada viva (ou 90 s) + veredicto do rc (tecto 180 s) -> `fork()` -> `alarm(20)`, `opendir("/dev")`, so' nomes -> `_exit(0)` | l. 19906 / 5668 / 5441 / 5664 | `GiroTron Desktop: sonda de volumes lancada (teclado=.. rato=.. eventos, rc=disco pronto, .. s)` |

Montagem FAT/NTFS e espaco livre: **so'** ao clique com o botao esquerdo numa
unidade do painel «Unidades» do Eolita (`eolite_diag_request`, l. 6500) ou ao
F5 (`eolite_diag_full = 1`, l. 8961-8981) -- regime de 2026-12-20.

## 2. Culpado da lentidao a montar e da instabilidade do teclado/rato

O **filho da sonda de volumes do desktop** (`eolite_diag_child()`):

- O VFS do MINIX 3.3 e' **um servidor unico**: enquanto o filho percorre `/dev`
  (551 nos) e faz `open()` + `gfat_mount`/`gntfs_mount` + `volume_info` a cada
  `cNdMpK`, as escritas do desktop (ficheiro e `/dev/fb0`) ficam em fila.
- Nas imagens anteriores a 2026-12-17/20 repetia-se **45 x 20 s = 15 min** de
  rondas: interface congelada depois de 12-15 frames, ciclo do desktop a 1 Hz
  (`iteracoes/s=1`, `loop_lentas=4`), teclado e rato mortos enquanto durava.
- No HP real, a sonda a correr cedo punha os `open()` de `/dev` a' frente da
  publicacao de `/dev/kbdmux` e `/dev/mousemux` -> GiroTron **sem teclado e sem
  rato**.
- E' o mesmo filho que, na arvore do `init` com `system NONE;` no `service
  init`, apanhava o `SYS_EXIT` negado -> `SYSTEM: denied request 53` + `for(;;)`
  (resolvido em S54F com `system BASIC;`).

## 2b. Actualizacao S56 (2026-12-25) -- o que faltava nesta sequencia no HP

A sonda do HP de 25-12 16:49 (imagem S54F) mostrou que o `rc.local` **nao
voltava**: ficava no `wait "$usb_startup_pid"` do worker do boot-log USB
(20 tentativas de 90 s a procura de um pendrive).  Como o `/usr/etc/rc` so'
sobe `random`, `pty`, `uds`, `ipc`, `log -dev /dev/klog` e `daemonize syslogd`
**depois** do `rc.local`, no HP nao havia `/var/log/messages`
(`/var/log` -> `/usr/log`) e o netinit ficava cego
(`mensagens dos drivers:` vazio).

S56: espera limitada a 60 s no `rc.local` (GT-S56); rasto do `rtl8169` em
`/var/run/girotron-rtl8169.log` (com `ipc ... vfs` e `uid 0;` no
`/etc/system.conf.d/rtl8169`); netinit com `repor_log` (log + syslogd),
`mensagens_rede` a dizer quando falta o ficheiro, `rasto_driver` no fim do log,
16 (EBUSY) do inet a derrubar e subir outra vez e DL_CONF com 20 s.
Entregavel S56: sha256
`9341d28c908c7e21c27402f701df6e816708ba420282cfd86f400ca3f1f32697`
(S54F em `.img.s55-bak`).  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 22.

## 2c. Actualizacao S57 (2026-12-25) -- indicador USB/NET e prova de Internet

- **Topo**: depois de `rede` o "USB" piscava amarelo/cinza.  O
  `refresh_started_indicators` lia `/var/run/girotron-usbd.started` em todas
  as iteracoes (20 Hz) e, com o VFS ocupado pelo netinit, um `stat` falhado
  punha cinza num frame.  GT-S57: marcadores lidos 1x/s, `usbd_started_seen`
  pegajoso, `inet_started_seen` ao fim de 2 falhas.  `/usr/bin/girotron`
  771 016 B md5 `a4bf82af...`; 45 screendumps (`qwin2`) todos com
  `USB=amarelo NET=amarelo` -- sem piscar.
- **Internet**: nao ha `netstat` nesta imagem, logo `gw` ficava vazio e o
  `ping` publico nunca era feito (`internet=nao` com Internet a funcionar).
  O netinit passou a pingar `8.8.8.8`/`1.1.1.1` directo (`/sbin/ping -c 1
  -w 3`) e, se falhar, deixa uma **prova tardia** em segundo plano (5 s em
  5 s ate' 150 s) que sobe o estado a `internet=internet`; so' o faz se o
  estado ainda for `CONFIGURADO ... internet=nao` (nao pisa um netinit novo).
  No QEMU (`qnet60`): `conectividade tardia: 8.8.8.8 respondeu ao fim de 5 s`
  e `/var/run/girotron-net.status` = `CONFIGURADO driver=e1000
  ip=10.0.2.15 internet=internet`.  No HP o NET deve passar cinza -> amarelo
  -> verde.
- **Linhagem**: `scan64.py`/`scan64img.py`/`scan64iso.py` -- 0 ELF 64 bits na
  RAM-root (603 i386), na imagem crua e nos 12 modulos do ISO.
- Entregavel S57: sha256
  `2130278cff60cf26e80c88d6fd549e3130ce4ee71145d014225925fb9ed51e52`
  (S56 em `.img.s56-bak`).  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 23.

## 2d. Actualizacao S58 (2026-12-26) -- o PCI nao mostrava a placa ao rtl8169

- **Sintoma**: depois de `rede` o `girotron-net.log` mostrava
  `rtl8169: probe: pci_first_dev sem dispositivo` -> `DL_CONF -> ENXIO`, o
  `e1000` morria em `panic: sys_irqsetpolicy failed: -1` e o `virtio_net` em
  `panic: No device found`; estado final `SEM-DRIVER` (icone NET amarelo).
- **Causa**: o ACL do `/etc/system.conf.d/rtl8169` (10 `pci device`) nao
  aceitava a placa do HP no `visible()` do servidor PCI, **ou** a placa ficava
  fora da tabela `pcidev[]` (ponte com Secondary Bus Number a 0: o
  `do_pcibridge` faz `continue` e o `complete_bridges()` numerava o bus sem o
  varrer).  O rasto do PCI nao tinha `vid:did` nenhum (`probe_bus_slot` x
  1024 linhas tapava a janela de 2048 B da sonda).
- **GT-S58**: `system.conf.d/rtl8169` com `pci class 2/0;` (+ o driver a
  filtrar `10ec:*`); `complete_bridges()` habilita a ponte e chama
  `probe_bus(i)`+`do_pcibridge(i)`; `service/pci` grava
  `dev`/`acl`/`first_dev`/`reserve`/`bridge_*` e deixa de gravar
  `probe_bus_slot`; e1000/virtio_net respondem DL_CONF **ENXIO** em vez de
  panicar; o netinit (`conta_sem_placa`) desiste do `hostaddr` em ~1 s quando o
  driver responde ENXIO (era 20 s por candidato) e o `rasto_pci()` leva as
  linhas `cls 02/`/`acl`/`first_dev` para o fim do `girotron-net.log`.
- **Ensaio QEMU (`qwin-s58c`, perfil do HP, NIC e1000)**: rtl8169 ve o e1000 e
  rejeita-o (ENXIO em 1 s), e1000 validado, DHCP `10.0.2.15`, 8.8.8.8 OK,
  estado `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`, zero
  panics; topo USB=amarelo NET=verde.  Montagem:
  `_tools/tmp-s58/S58-rede-PCI-ACL.png`.
- Entregavel S58: sha256
  `91d1edce3af77904efbd08ed1a4d583a29e2f0d6e2d52579378a0f7ad63552e6`
  (S57 em `.img.s57-bak`).  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 24.

## 2e. Actualizacao S59 (2026-12-26) -- a placa do HP e' uma Broadcom BCM5762

- **Sintoma (sonda da S58 no HP)**: a placa apareceu no rasto do PCI como
  `dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00`; o rtl8169 viu-a
  (`probe: visivel devind=27 14e4:1687`) e rejeitou-a (`sem placa Realtek
  suportada`) -> `DL_CONF -> ENXIO`.  `14e4:1687` e' a **Broadcom BCM5762**
  (NetXtreme) e o MINIX nao tem driver Broadcom.
- **GT-S59**: driver novo `service/bcm5762` -- nucleo tg3 do iPXE
  (`tg3_hw.c`/`tg3_phy.c`, GPL2) + ligacao `libnetdriver` como o rtl8169 +
  ASIC 5762 como no tg3 da Linux 6.6 (`GEN2_PRODID_ASICREV`, `57765_PLUS`,
  PHY `0x85803780`); `etc/system.conf.d/bcm5762` com `pci device 14e4:1687;`
  + `pci class 2/0;`; `bcm5762` em 2.o na lista cega do netinit
  (`($i/5)`), `conta_sem_placa` dele e `rasto_driver` a ler
  `/var/run/girotron-bcm5762.log`, `/tmp/...` e as linhas do
  `/var/log/messages`.
- **Duas licoes do MINIX que os ensaios deram** (valem para qualquer driver):
  1. um servico corre como `SERVICE_LOGIN` (**uid 12**) e o `/var/run` e o
     `/tmp` sao `0755` do root -> `open(O_CREAT)` da' **EACCES**; o netinit
     tem de criar e `chmod 666` o ficheiro de rasto antes do `service up`
     (`preparar_rasto()`);
  2. uma linha montada com `vsnprintf` + `buf[n++] = '\n'` fica **sem NUL**;
     quem a passar a `printf("%s", ...)` le lixo da pilha -> `buf[n] = '\0'`.
- **Ensaio QEMU (`qwin-s59g`, perfil do HP, NIC e1000)**: rtl8169 e bcm5762
  respondem ENXIO em 1 s (o QEMU nao emula Broadcom), o rasto do bcm5762 sai
  inteiro em `/var/run/girotron-bcm5762.log`, o e1000 e' validado e o estado
  final e' `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`.
  Cartao de prova: `_tools/tmp-s59/S59-bcm5762.png`.
- Entregavel S59: sha256
  `8c29a8e7d818366c4722c434394b7913c91143eb37573b4b6fbb53319c076587`
  (S58 em `.img.s58-bak`).  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 25.
- **No HP**: correr `rede`; o `rasto do driver bcm5762` tem de mostrar
  `probe: visivel devind=27 14e4:1687` (e nao "sem Broadcom BCM5762") e
  depois os marcos do tg3 (inventario/PHY/MAC/link).

## S60 (2026-12-27) -- a rede do HP presa em `A-LIGAR driver bcm5762 (2/5)`

Sonda do HP de 27-12 09:19 (imagem S59): o `girotron-net.log` acaba as 09:17:29
em `derrubar bcm5762: service down bcm5762_0 exit=0`; o `inet` falhou as 3
tentativas (`125`, `1`, `1`: `service: fatal error: no passwd file entry for
'service'` e `/tmp/girotron-bounded.829: error 22`) e o `sh` do netinit (pid
829) **desapareceu sem trap** -- o `procs` do vigia tem 39 e nao o 829.  O
`/var/run/girotron-net.lock` ficou e o `net_activate()` do desktop
(`access(lock) == 0 -> return`) passou a recusar todos os `rede`/`inet`: o
estado ficava preso e o `ping` dizia `inet: ultimo resultado do netinit:
A-LIGAR driver bcm5762 (2/5)`.  O `bcm5762` nao teve culpa: sem `inet` nao ha
`DL_CONF` (o rasto do driver tem so' o `init`).

- **Correccoes (GT-S60, so' `etc/girotron-netinit`)**: guardiao do lock (filho
  com `kill -0 $net_pid` a 2 s; se o netinit morrer sem trap, `rmdir` do lock,
  apaga o pid e publica `A-LIGAR? netinit (pid N) morreu sem terminar`);
  `try_driver` com 4 tentativas de `service up`; `inet_apontar` com 6
  tentativas / `sleep 2` + `inet_nosso`; `mensagens_rede` com
  `pagefault`/`VM: `/`sem memoria`/`getpwnam`/`Invalid argument`.
- **Ensaio qwin-s60 (QEMU, perfil do HP, NIC e1000)**: netinit 77 s, rtl8169 e
  bcm5762 `DL_CONF nao fechou (driver sem placa)` em 1 s, e1000 validado,
  DHCP 10.0.2.15, `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`,
  `ping gw rc=0`, `ping publico rc=0`.  Cartao:
  `_tools/tmp-s60/S60-rede-lock.png`.
- Entregavel S60: sha256
  `09e123073f1543745f6d25aae5e3d05d7114d5dff476082538f8afeb97bf7192`
  (S59 em `.img.s59-bak`); `etc/girotron-netinit` 56 288 B `aa38facb...`.
  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 26.

## S61 (2026-12-27) -- o `bcm5762` nunca correu: o `service` saiu com 0

Sonda do HP de 27-12 11:16 (imagem S60): `up bcm5762 ... exit=0` mas o `service`
disse `"/usr/pkg/etc/system.conf.d/bcm5762", line 1: parse error at ''` e
`/etc/girotron-netinit: cannot create /tmp/girotron-bounded.902: is a
directory`; o rasto `/var/run/girotron-bcm5762.log` ficou **VAZIO** e o rasto
do PCI nao tem `acl entry=2 label=bcm5762_0` -> **o driver nao correu** e o
`inet` ficou pendurado no `NWIOGETHSTAT`.  O `bounded` leu um **directorio**
como status (`[ -s ]` verdadeiro + `cat` do directorio) e o `service` morre no
`config_read` do libc (`fopen` com errno != ENOENT -> `"<ficheiro>", line 1:
<strerror>` + `exit(1)`) com o EINVAL do VFS no
`/usr/pkg/etc/system.conf.d/<label>` (NAO existe nesta RAM-root).

- **Correccoes (GT-S61, so' `etc/girotron-netinit`, 64 439 B)**: `bounded` com
  status por chamada (`/tmp/girotron-bounded.$$.$bounded_seq`) e so' ficheiro
  regular (`[ -f ] && [ -s ]`); `service_falou_no_log` (saida do `service` com
  `parse error`/`Invalid argument`/`no passwd`/`not found in`/`couldn't get
  stat`/`is a directory` -> tentativa falhada mesmo com exit=0);
  `driver_tem_rasto` (rtl8169/bcm5762 com `anunciado` no rasto, que o
  `preparar_rasto <cand>` trunca); `service up ... -config
  /etc/system.conf.d/<cand>` (um `fopen` so'); `derrubar_driver` traz o rasto
  do candidato; o guardiao so' publica `A-LIGAR?` se o estado e' `A-LIGAR`;
  `diagnostico_vfs` no SEM-DRIVER (`/dev/null`, `/tmp`, `/var/run` e as linhas
  VM/VFS); `mensagens_rede` com `out of memory`/`bogus endpoint`/
  `handle_memory`/`anon_pagefault`/`ENOMEM`/`VFS`.
- **Ensaio qwin-s61 (QEMU, perfil do HP, NIC e1000)**: netinit 90 s,
  `-config` aceite, rtl8169 e bcm5762 com rasto e `acl label=bcm5762_0` no PCI
  (ENXIO em 1 s), e1000 validado, DHCP 10.0.2.15, `CONFIGURADO driver=e1000
  ip=10.0.2.15 internet=internet`, `ping gw rc=0`, `ping publico rc=0`.
  Cartao: `_tools/tmp-s61/S61-driver-verificado.png`.
- Entregavel S61: sha256
  `0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119`
  (S60 em `.img.s60-bak`); `etc/girotron-netinit` 64 439 B `aee6fd4b...`.
  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 27.


## 3. Estado: sonda mantida

O filho e' hoje a **unica** origem das linhas `src|` do painel «Unidades» (sem
ele so' ficam «RAM-disk /» e «Ambiente de Trabalho») e do censo de `/dev`
(som/mixer, `usb_disk*`).  Nao foi removido; as opcoes (1)-(4) estao em
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 21.3 e a decisao e' do operador.
