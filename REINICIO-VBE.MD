# REINICIO-VBE.MD — como a escolha do modo de video (VBE) sobrevive ao reinicio

Documento de referencia (so' documentacao; nao descreve alteracoes de codigo).
Data: 2026-12-20. Projeto: GiroTron / MINIX 3.3 (`girotron-15b-llama2-final-menu7-model.img`).

Objetivo: explicar **qual o metodo** com que o painel do monitor (janela "VBE
WxH" da barra de topo) guarda a resolucao/cor escolhidas para que o arranque
seguinte as aplique, e **quais os limites** desse mecanismo.

Ficheiros de codigo envolvidos (ja' existentes):

| Ficheiro | Papel |
|---|---|
| `minix/commands/girotron/girotron_desktop.c` | painel do monitor; escrita e restauro do registo (`video_record_open`, `video_record_write`, `video_record_restore`, `video_bootcfg_apply_mode`, `video_bootcfg_restore`, `video_apply_pending_mode`); leitura do framebuffer (`fb_query`, `open_framebuffer`) |
| `sys/arch/i386/stand/boot/boot2.c` | leitura do registo no arranque (`girotron_vesa_record`, `girotron_le32`) |
| `sys/arch/i386/stand/lib/vbe.c`, `minix/upstream-stand/lib/vbe.h` | override do modo (`vbe_override_set`, `command_vesa`, `vbe_set_mode`, `vbe_commit`, `vbe_find_mode_xyd`, `vbe_try_safe_fallbacks`) |
| `sys/arch/i386/stand/lib/exec.c` | entrega do modo ao kernel (`framebuffer_configure`, `btinfo_framebuffer`, `struct minix_framebuffer_info`) |
| kernel: `minix/kernel/arch/i386/pre_init.c`, `minix/kernel/system/do_getinfo.c` | validacao e publicacao (`get_framebuffer_info`, `do_getinfo(GET_KINFO_FRAMEBUFFER)`) |
| `/service/fb`: `minix/drivers/video/fb/fb.c`, `arch/i386/fb_arch.c` | validacao, mapeamento do framebuffer e ioctls (`FBIOGET_VSCREENINFO`, `FBIOGET_FSCREENINFO`, `FBIOPUT_VSCREENINFO`, `FBIOPAN_DISPLAY`) |
| `_tools/tmp-build-monitor.sh` | compila o monitor (copia `boot2.c`, `vbe.c`, `vbe.h`, `biosnextboot.S` e o `Makefile` do `lib`) |
| `_tools/tmp-make-vesa-disk.py` | utilitario de ensaio: cria um disco com o registo no LBA 1 |

## 1. O problema

O modo de video e' fixado **antes do kernel**, pelo monitor de arranque (VBE
BIOS) -- depois disso o `/service/fb` e o desktop apenas **leem** o modo e nao o
conseguem mudar (o `FBIOPUT_VSCREENINFO` so' aceita o modo do arranque).

Na primeira versao o painel reescrevia a linha `menu=` do `BOOT.CFG` do
ISO9660. No PC real o ISO vive num pendrive USB e **nao existe processo capaz
de gravar no disco USB** (nao ha' escrita USB): a gravacao falhava sempre.

O metodo atual guarda a escolha num **sector do disco fixo (AHCI)** -- o unico
suporte gravavel pelo MINIX que o BIOS tambem sabe ler no arranque.

## 2. Visao geral do metodo

```
DESKTOP (painel VBE)                       DISCO FIXO (AHCI)            MONITOR (BIOS, arranque seguinte)
=====================                      ==================           =================================
IMPLANTAR -> video_bootcfg_apply_mode()
  -> video_record_write(w,h,bpp)
       video_record_open(): /dev/c0d0..     LBA 0: MBR (55 AA)
       exige MBR valido + part.1 start>=2                        girotron_vesa_record():
       guarda backup do LBA 1                                   para dev=0x80..0x83:
       escreve sector "GTVESA01"+w+h+bpp+soma  ->  LBA 1          set_geometry(); readsects(1,1)
       sync()                                                    valida magic/soma/limites
                                                                 vbe_override_set("WxHxBB")
                                                                   vbe_find_mode() no firmware
                                                                   vbe_override_active = 1
                                                                 command_vesa() ignora o BOOT.CFG
                                                                 vbe_commit() -> vbe_set_mode()
                                                                 framebuffer_configure() -> btinfo
                                                                 exec.c: minix_framebuffer_info (multiboot)
                                                                 kernel valida -> GET_KINFO_FRAMEBUFFER
                                                                 /service/fb mapeia a BAR VGA
                                                                 desktop: fb_query(FBIOGET_VSCREENINFO)
```

## 3. Formato do registo (1 sector de 512 bytes, tudo little-endian)

| Offset | Tamanho | Campo | Notas |
|---|---|---|---|
| 0..7 | 8 B | magic `"GTVESA01"` | ASCII, sem `\0` |
| 8..11 | u32 | largura | ex.: 1366 |
| 12..15 | u32 | altura | ex.: 768 |
| 16..19 | u32 | bits por pixel | 16 ou 32 |
| 20..23 | u32 | soma de controlo | `sum(buf[0..19]) & 0xFFFFFFFF` |
| 24..511 | 488 B | zeros | reservado |

Constantes no desktop: `VIDEO_RECORD_MAGIC "GTVESA01"`, `VIDEO_RECORD_LBA 1U`,
`VIDEO_RECORD_SECTOR 512U`. No monitor: `GIROTRON_VESA_MAGIC "GTVESA01"`.
O registo vive no **LBA 1** do disco fixo -- o espaco entre o MBR (LBA 0) e a
1a particao (tipicamente no LBA 2048).

## 4. Escrita (desktop — painel do monitor)

Fluxo: botao **IMPLANTAR** -> `video_apply_pending_mode()` ->
`video_bootcfg_apply_mode(width, height, bpp)`.

1. `video_record_write(width, height, bpp)` e' tentado **primeiro**.
   - `video_record_open(&device)` percorre os candidatos
     `/dev/c0d0`, `/dev/c0d1`, `/dev/c1d0`, `/dev/c2d0`, `/dev/c3d0` com
     `open(..., O_RDWR)`;
   - le o LBA 0 (512 B) e exige a assinatura de MBR `0x55` em 510 e `0xAA` em 511;
   - le a **entrada 1** da tabela de particoes (offset 446): tipo `mbr[446+4]`
     tem de ser diferente de 0 e o LBA inicial (`mbr[446+8..11]`, LE) tem de
     ser **>= 2** (garante que o LBA 1 nao pertence a particao nenhuma);
   - o primeiro candidato que satisfaz fica escolhido; os outros sao saltados.
   - Se nao houver candidato valido, devolve erro e o painel cai no caminho
     antigo (ISO/BOOT.CFG -- ver seccao 7).
2. Backup: na primeira gravacao le o sector do LBA 1 para
   `video_record_backup[512]` e marca `video_record_backup_valid`.
3. Monta o sector (zeros + magic + largura + altura + bpp + soma dos 20
   primeiros bytes) e grava-o no LBA 1 (`video_pwrite`, 512 B), seguido de
   `sync()` e `close()`; `video_record_used = 1`.
4. Regista no log de arranque:
   `monitor: registo de video gravado em <dev> LBA 1 (vesa WxHxBB)`.
5. O painel marca `video_bootcfg_pending = 1` e abre o modal de reinicio
   (temporizador de 10 s).

Cancelar antes de reiniciar: `video_cancel_pending_adjustments()` ->
`video_bootcfg_restore()`; se `video_record_used`, chama
`video_record_restore()`, que reabre o disco e **reescreve o sector original**
do LBA 1 a partir do backup (`monitor: registo de video anulado (LBA 1 reposto
em <dev>)`).

Nota: o registo e' **um so'** (global), nao por entrada do menu; e aplica-se a
qualquer opcao do menu que corra o comando `vesa`.

## 5. Leitura no arranque (monitor de arranque = modulo BOOT)

`girotron_vesa_record()` e' chamada em `boot2()` **depois** de
`parsebootconf(BOOTCONF)` e **antes** do menu (`doboottypemenu()`).

Para cada disco BIOS `dev = 0x80 .. 0x83`:

1. `struct biosdisk_ll ll` com `ll.dev = dev`; `set_geometry(&ll, NULL)`
   (se falhar, disco inexistente: salta);
2. exige `ll.type == BIOSDISK_TYPE_HD` (nao tenta disquete nem CD);
3. `readsects(&ll, 1, 1, buf, 0)` -- le **o LBA 1** (1 sector, 512 B);
4. valida o registo:
   - `memcmp(buf, "GTVESA01", 8) == 0`;
   - `largura = le32(buf+8)`, `altura = le32(buf+12)`, `bpp = le32(buf+16)`;
   - `soma = buf[0]+...+buf[19]` tem de ser igual a `le32(buf+20)`;
   - `640 <= largura <= 4096`, `480 <= altura <= 4096`, `bpp` em {16, 32};
5. se valido: monta o texto `"WxHxBB"` (`snprintf`) e chama
   `vbe_override_set(mode)`; **para no primeiro disco valido**.

Se nenhum disco tiver um registo valido, nada muda: fica o `vesa ...` do
`BOOT.CFG`.

## 6. Aplicacao do modo (monitor -> kernel -> /service/fb -> desktop)

1. `vbe_override_set(mode)` (`vbe.c`): `vbe_find_mode(mode)` ->
   `vbe_find_mode_xyd(x, y, depth)` percorre a lista de modos VBE do firmware
   e exige: modo linear (`ModeAttributes` bits 0x01/0x08/0x10), 1 plano,
   modelo "packed"/"direct", 16 ou 32 bpp, `XResolution/YResolution` pedidos e
   `BitsPerPixel == depth`. Se nao existir:
   `GiroTron: registo de video <modo> nao existe no firmware; fica o vesa do
   BOOT.CFG` e o override **nao** e' ativado. Se existir:
   `vbe_override_active = 1`, `vbe_override_mode = modenum`,
   `GiroTron: registo de video do disco: <modo> (modo 0x...)`.
2. `command_vesa(cmd)`: com `vbe_override_active`, faz
   `vbestate.modenum = vbe_override_mode; return;` -- o `vesa on` / `vesa
   1024x768x32` do `BOOT.CFG` deixa de decidir.
3. `vbe_commit()` (chamado em `exec.c` ao carregar o kernel): se
   `vbestate.modenum > 0`, `vbe_set_mode(modenum)`; se falhar, tenta
   `vbe_try_safe_fallbacks()` com `vbe_safe_resolutions` = **1024x768, 800x600,
   640x480** (32 e 16 bpp); se tudo falhar, `vbestate.modenum = 0` e fica o modo
   atual (texto).
4. `vbe_set_mode(modenum)` valida antes de programar o modo (BIOS VBE):
   - `PhysBasePtr != 0`, `XResolution/YResolution != 0`, bpp 16 ou 32;
   - masks RGB exatas: 16 bpp `5/6/5` em `11/5/0`; 32 bpp `8/8/8` em `16/8/0`;
   - `stride = BytesPerScanLine` (ou `LinBytesPerScanLine` se VBE >= 3.0 e
     diferente de 0), com `stride >= largura*bpp/8` e `stride <= 1 MiB`;
   - programa o modo (`biosvbe_set_mode`), preenche `struct btinfo_framebuffer`
     e chama `framebuffer_configure(&fb)`.
5. `exec.c` (multiboot): se `vbe_commit() == 0` e `btinfo_framebuffer.physaddr
   != 0`, aloca `struct minix_framebuffer_info` com magic/versao/tamanho,
   physaddr, width, height, stride, depth, rnum/gnum/bnum, rpos/gpos/bpos e
   vbemode; aponta `mbi->mi_minix_framebuffer_info` e liga
   `MULTIBOOT_INFO_HAS_MINIX_FRAMEBUFFER`.
6. Kernel (`pre_init.c`, `get_framebuffer_info`): valida
   (`framebuffer_info_valid`): magic/versao/tamanho; `physaddr` 0x1000..
   0xFFFFFFFF; width/height 1..8192; depth 8/15/16/24/32; `stride >=
   ceil(width*depth/8)` e `stride <= 1 MiB`; `length = stride*height` > 0 e <=
   256 MiB; `end <= 4 GiB`; campos de cor (`pos < depth` e `size <= depth-pos`)
   e `rnum/gnum/bnum != 0` (depth != 8). Se invalido:
   `MINIX: ignoring invalid VBE framebuffer metadata`.
7. `/service/fb` (`arch_fb_init`, `fb_arch.c`): le o mesmo info por
   `sys_getinfo(GET_KINFO_FRAMEBUFFER)`; aceita 32 bpp 8/8/8 (16/8/0) ou 16 bpp
   5/6/5 (11/5/0); `stride >= width*depth/8` e <= 1 MiB; `size <= 256 MiB`;
   localiza a BAR PCI VGA que contem o framebuffer, mapeia-a
   (`SYS_PRIV_ADD_MEM` + `vm_map_phys64`) e expoe `fb_var_screeninfo` /
   `fb_fix_screeninfo`; `FBIOPUT_VSCREENINFO`/`FBIOPAN_DISPLAY` **so' aceitam o
   modo do arranque** (outro modo -> `EINVAL`).
8. Desktop (`open_framebuffer`): `fb_query(fd, 1, ...)` = `FBIOGET_VSCREENINFO`
   (`_IOR('V',1,struct fb_var_screeninfo)`; em MINIX `_IOR` = **IOC_OUT =
   0x40000000**) e `fb_query(fd, 3, ...)` = `FBIOGET_FSCREENINFO`. Se falhar,
   le o modo por `sys_getinfo(GET_KINFO_FRAMEBUFFER)`; se tambem falhar, tenta
   `FBIOPUT_VSCREENINFO` 1024x768x32 (so' passa se o modo do arranque for esse).
   Valida no desktop: `xres/yres` 1..8192; bpp 16/32; masks exatas (8-8-8 ou
   5-6-5; se vierem zeros em 32 bpp assume 8-8-8); `line_length >= xres*bpp/8`
   e multiplo de `bpp/8`; framebuffer e buffer de pixels <= 64 MiB cada.

## 7. Caminho alternativo: BOOT.CFG no ISO9660 (usado se o LBA 1 nao for seguro)

Se nenhum dos discos fixos tiver MBR valido com a 1a particao em LBA >= 2, o
`video_bootcfg_apply_mode()` cai no metodo antigo (`monitor: registo no disco
indisponivel; a tentar o BOOT.CFG do ISO`):

- candidatos em `video_bootcfg_devices[]`: `/dev/c0d0p0`, `/dev/c0d1p0`,
  `/dev/c0d2p0`, `/dev/c0d3p0`, `/dev/usb_disk0..3`, `/dev/usb_disk`, e
  `/dev/c0d0p1..3` (ate' `c0d3p3`);
- procura o volume ISO9660 pelo PVD ("CD001" no sector 16) e, se o ISO nao
  comecar no byte 0 do no', varre os primeiros **256 KiB** com
  `video_bootcfg_scan_iso()` e guarda o `base` (offset do volume), que passa a
  ser somado a todas as leituras/escritas (`video_bootcfg_locate(fd, base, ...)`,
  `video_bootcfg_write`, backup/reposicao);
- localiza o `BOOT.CFG` no directorio raiz, troca o comando `vesa ...` da 1a
  linha `menu=` por `vesa WxHxBB`, grava o bloco de 2048 B e acerta o tamanho
  no registo do directorio (LE em +10, BE em +14); guarda o original em
  `video_bootcfg_backup` para repor.

Limites deste caminho: o suporte tem de ser gravavel (o ISO num pendrive USB
**nao e'**: nao ha' escrita USB) -- por isso e' apenas uma rede de seguranca
para imagens em disco/QEMU. Este e' o caso da imagem `.img` de ensaio: a sua
particao 1 (tipo 0x81, MINIX) comeca no **LBA 0**, logo `start_lba < 2` e o
registo no LBA 1 e' recusado de proposito (protege o ISO9660).

## 8. Limites do metodo (registo no LBA 1)

**Onde grava**
- Apenas nestes 5 nos: `/dev/c0d0`, `/dev/c0d1`, `/dev/c1d0`, `/dev/c2d0`,
  `/dev/c3d0` (disco inteiro, aberto `O_RDWR`);
- exige MBR com assinatura `55 AA` e **1a particao** com tipo != 0 e LBA
  inicial >= 2. Sem isso, nao grava (cai no ISO/BOOT.CFG);
- o LBA 1 tem de estar livre: com a 1a particao em 2048 (tipico) esta'; com
  particoes a comecar no LBA 1, nao grava;
- **um so' sector (512 B)** e **um so' registo global** (nao por opcao do menu);
- integridade minima: magic `GTVESA01` + soma dos 20 primeiros bytes (sem CRC);
  um sector corrompido e' ignorado no arranque (fica o BOOT.CFG);
- `sync()` depois de escrever; nao ha' escrita num pendrive USB (nao existe
  driver de escrita).

**Como e' lido**
- no arranque, por interrupcao 13h (BIOS) nos discos 0x80..0x83
  (`biosdisk_ll: set_geometry` + `readsects`), LBA 1, 1 sector;
- so' discos do tipo "HD" (um disco USB que o BIOS apresente como HD tambem
  entra); se o BIOS nao listar o disco fixo, o registo nao e' visto;
- o primeiro disco com registo valido ganha.

**Que modos sao aceites**
- `640 <= largura <= 4096`, `480 <= altura <= 4096`, `bpp` 16 ou 32 (limites do
  proprio monitor ao validar o registo);
- o modo tem de existir no VBE do firmware: linear, 1 plano, packed/direct,
  16 bpp com masks 5/6/5 (posicoes 11/5/0) ou 32 bpp com masks 8/8/8 (16/8/0),
  `stride >= largura*bpp/8` e `<= 1 MiB`;
- se nao existir: mensagem `GiroTron: registo de video <modo> nao existe no
  firmware; fica o vesa do BOOT.CFG` e fica o modo do `BOOT.CFG`
  (opcao 1 e 2..5: `vesa 1024x768x32`);
- o painel oferece: 1600x1200, 1280x1024, 1366x768, 1024x768, 800x600, 640x480
  e cores 16/32 bits (`video_mode_rows[]`, `video_sel_bpp`).

**Limites do consumidor (kernel, fb, desktop)**
- kernel: width/height <= 8192, depth 16/32 (8/15/24 aceites pelo kernel mas o
  fb nao), stride <= 1 MiB, `stride*height <= 256 MiB`, fim <= 4 GiB;
- `/service/fb`: so' 32 bpp 8/8/8 ou 16 bpp 5/6/5; `FBIOPUT_VSCREENINFO` so'
  aceita o modo do arranque (outro -> `EINVAL`);
- desktop: `xres/yres <= 8192`, line_length >= xres*bpp/8 e multiplo de bpp/8,
  framebuffer e buffer de pixels <= 64 MiB; em 16 bpp o flush usa um buffer
  temporario de 4096 pixeis (largura <= 4096);
- se o modo do registo existir mas o `vbe_set_mode` falhar, o `vbe_commit`
  tenta os modos seguros 1024x768 -> 800x600 -> 640x480 (32/16 bpp).

**Outros limites**
- o registo e' aplicado a qualquer opcao do menu que tenha `vesa` (o override
  vive no `command_vesa`, nao no menu);
- nao ha' validacao de versao/formato alem do magic+soma; um valor estranho
  dentro dos limites (ex.: 1600x1200 sem modo no firmware) e' simplesmente
  ignorado;
- clonar o disco leva o registo com ele (fica no LBA 1 da copia);
- nao existe "por utilizador" nem "por entrada de menu": e' da maquina.

## 9. Recuperacao / cancelar

- **Antes de reiniciar**: o modal de reinicio tem "cancelar" ->
  `video_cancel_pending_adjustments()` -> `video_bootcfg_restore()`; se o
  registo foi usado, `video_record_restore()` repoe o sector original do LBA 1
  (o backup lido antes da primeira gravacao).
- **Depois de reiniciar**: o modo do registo e' aplicado por todas as opcoes
  com `vesa`. Para mudar, abrir o painel e escolher outro modo (o registo e'
  reescrito). Para **anular** o registo sem interface, basta apagar/estragar o
  LBA 1 do disco fixo (ex.: `dd` de 512 zeros no offset 512): o monitor ignora
  o sector invalido e fica o `vesa 1024x768x32` do `BOOT.CFG`.
- Se um modo gravado nao abrir a interface (ex.: firmware/desktop recusarem),
  o painel nao esta' acessivel: a recuperacao e' a do paragrafo anterior
  (anular o LBA 1). O `vbe_commit` ainda tenta os modos seguros
  1024x768/800x600/640x480 antes de desistir.

## 10. Ensaios que validaram o mecanismo (QEMU, perfil do alvo)

Disco 0 = imagem GiroTron; disco 1 = disco sintetico de 32 MiB com MBR
(particao 1 tipo 0x0C, start 2048) e o registo no LBA 1, criado por
`_tools/tmp-make-vesa-disk.py <img> <largura> <altura> <bpp>`:

| Ensaio | Registo no LBA 1 | Resultado |
|---|---|---|
| S32/S35 | `800x600x32` (antes da correcao do `fb_query`) | monitor aplicou 800x600; desktop preso em `aguardando framebuffer ... errno 22` (o `fb_query` usava IOC_IN nos GET -> ENOTTY; caia no PUT 1024x768 -> EINVAL) |
| S36 | `800x600x32` | **interface a 800x600** (`test-results/s36-1.png`) |
| S37 | `1366x768x32` | firmware do QEMU (SeaBIOS/ati-vga) **nao tem** o modo -> override ignorado -> 1024x768 do BOOT.CFG; interface abre (`s37-1.png`) |
| S38 | `1280x1024x32` | **interface a 1280x1024** (`s38-1.png`) |

Nota sobre o `fb_query` (corrigido em 2026-12-20): em MINIX `_IOR` = IOC_OUT =
`0x40000000` e `_IOW` = IOC_IN = `0x80000000`; o `fb_query` passou a usar
IOC_OUT nos pedidos de leitura (`FBIOGET_VSCREENINFO` = `_IOR('V',1,...)`,
`FBIOGET_FSCREENINFO` = `_IOR('V',3,...)`), com IOC_IN e a versao sem tamanho
como compatibilidade.

## 11. Resumo rapido

| Pergunta | Resposta |
|---|---|
| Onde fica guardado? | 1 sector de 512 B no **LBA 1 do disco fixo (AHCI)**, entre o MBR e a 1a particao |
| Formato? | `"GTVESA01"` + largura(u32) + altura(u32) + bpp(u32) + soma(u32) + zeros |
| Quem grava? | o desktop, no botao IMPLANTAR do painel do monitor (`video_record_write`) |
| Quando grava? | so' se houver `/dev/c0d0`..`/dev/c3d0` com MBR `55 AA` e 1a particao em LBA >= 2 |
| Quem le? | o monitor de arranque (modulo BOOT), `girotron_vesa_record()`, discos BIOS 0x80..0x83, LBA 1 |
| Como aplica? | `vbe_override_set()` -> `command_vesa` ignora o BOOT.CFG -> `vbe_commit()` -> `vbe_set_mode()` -> `framebuffer_configure()` -> multiboot -> kernel -> `/service/fb` -> desktop |
| E se o modo nao existir no firmware? | registo ignorado; fica o `vesa 1024x768x32` do `BOOT.CFG` |
| E se nao houver disco com LBA 1 livre? | cai no caminho antigo (reescrever o `BOOT.CFG` do ISO9660, so' se o suporte for gravavel) |
| Como cancelar? | "cancelar" no modal de reinicio repoe o sector original; ou apagar o LBA 1 |
| Ha' USB? | **nao**: o pendrive nao e' gravavel pelo MINIX; o registo vai para o disco fixo |




