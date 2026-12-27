# Inventario da linha de montagem — GiroTron MINIX 3.3.0

Documento de rastreio: **o que entra em cada imagem, por que ordem, e como
reconstruir**. Atualizado a 2026-12-12 (ver `USB-ERROS-E-RESOLUCOES.md` §39:
as imagens das rondas 7.c e 7.d ficaram experimentais e a linha voltou a esta).
Atualizado a 2026-12-13: a **imagem entregavel** e' a da linhagem 15b semPAE
(ver o bloco imediatamente abaixo).

## Imagem entregavel — `girotron-15b-eolita-noscan.img` (2026-12-13)

```
_tools/downloads/girotron-15b-eolita-noscan.img
sha256 02c13e9d534c9f014def7b37897a213718382892b8c3294f87f1a63b6b7c017c
295 698 432 bytes (282 MiB)
```

* Base **nao alterada**: `_tools/downloads/girotron-15b-ahci-amd.img`
  sha256 `76f40b679e0073a990839c12eb269e914f00cce46bfc79d1e1b3a0568b1cc02a`.
* Binarios **embutidos** (medidos com `Patch-GiroTron-RamRootFile.py --dump`):
  * `/usr/bin/girotron` (Eolita) sha256
    `9c0e103ac0f0ed4273c08ee5ef65fd7dce34de491ec763822ff3fabda0ca9c3b`;
  * `/usr/etc/rc.local` sha256
    `10bf8f898e462fd3cdb8f300e54db2d1ba1cf14a97e80d25773656be5d5facd1`
    (igual a fonte `minix/releasetools/girotron-15b-rc.local`);
  * `/etc/devmand/scripts/block` sha256
    `cb92f3474b0777f4eed35ba4f99bac2ffbf8be6d2c5c56e26a03787effccdff0`
    (igual a fonte `minix/releasetools/girotron-devmadm-block.sh`);
  * `/service/ahci` sha256
    `3a6417d09e79ce01e7fefbee40e48bde6438d12c2dcced4a22ad22175156d9f3`.
* Fontes correspondentes: `minix/commands/girotron/girotron_desktop.c` sha256
  `3b5b9ec4cc31276fbc04cfbfc45c9f071a168d65e272994f7531c4e45932d214`,
  `minix/drivers/storage/ahci/ahci.c` sha256
  `4a6a6ec8066b5129ba7c18e817e88f6a09ddc42e3314eb3f1179dc2dc7e9f974`.
* Reconstrucao (build): `sh _tools/Build-GiroTron-Eolita-Noscan.sh`
  (ou `--detach`, que corre em `setsid nohup` e grava o log em
  `/tmp/girotron-build-final.log`).
* Verificacao final: `sh _tools/tmp-final.sh` — compara os hashes embutidos com
  as fontes e recusa a imagem se o sha256 divergir ou se `block`/`rc.local`
  tiverem CRLF.
* Contrato: linhagem **15b semPAE** (nunca misturar com a linha PAE/AVX v69);
  `block` e `rc.local` entram em **LF**.

## 0. Imagem com audio HDA, Player, Eolita da 1.a implementacao, sonda de unidade e `ahci` com diagnostico AMD (a mais recente)

```
_tools/downloads/girotron-15b-ahci-amd.img
sha256 76f40b679e0073a990839c12eb269e914f00cce46bfc79d1e1b3a0568b1cc02a
```

* Igual a imagem do §1 **mais**:
  * o driver de audio HDA: `/service/hdaudio` (74 329 B, inode 697) e
    `/etc/system.conf.d/hdaudio` (856 B, inode 648) — sem `vm BASIC`;
  * o `girotron_start_hdaudio()` no `/usr/etc/rc.local` (104 310 B, inode 1122,
    chamado no fim de `start_pci_service`, com o `pci` ja ativo);
  * o utilitario **`/usr/bin/player`** (213 923 B, inode 814, entrou por
    `--rename` de `/usr/bin/bdes`, que nao e usado);
  * o **som de abertura** em `/service/sb16` (1 325 622 B, inode 739 — substitui
    o driver ISA sb16, hardware que estas maquinas nao tem). E o
    `mixkit-intro-transition-1146.wav` (7,51 s, estereo 44,1 kHz 16 bits),
    guardado no projeto em `_tools/sounds/girotron-startup.wav`; o `rc.local`
    move-o para `/desktop/sons/girotron-startup.wav` no arranque;
  * a pasta de sons `/desktop/sons` (com o atalho `/sons`) e o som de abertura
    tocado pelo desktop com `once <wav>` no mesmo player residente;
  * o `girotron` com o programa **"Player de audio"** (letra **P** no dock e
    atalho **ALT+P**), com a correcao do volume e a ordem de cliques
    janelas-antes-dos-icones (ver `USB-ERROS-E-RESOLUCOES.md` §30 e §31);
  * **ronda 2026-12-11 (3.a)**: o *payload* do `SET_AMP_GAIN_MUTE` passou a
    levar os bits 13:12 (LEFT|RIGHT) e o driver desmuta todos os amps do AFG
    (§32 do mesmo documento) — era a causa de **nao se ouvir nada no HP** com o
    driver a "funcionar" no QEMU;
  * **ronda 2026-12-11 (3.a)**: `eolite_device_probe()` no Eolita — o `open` de
    uma unidade passa a ser sondado num filho com 2 s de limite, o que **acabou
    com o congelamento do desktop** ao premir ENTER numa particao sem driver
    (§33). **Revertido na ronda 6.a** a pedido do operador (§35.4): o `open`
    voltou a ser direto, como na 1.a implementacao;
  * as **setas no contentor das unidades** do Eolita (TAB da o foco; cima/baixo
    percorrem, PAGE/HOME/END saltam, ENTER monta) e o contorno de foco;
  * **unidades do Eolita = a lista da 1.a implementacao (ronda 6.a de
    2026-12-11, `USB-ERROS-E-RESOLUCOES.md` §35)**: o operador reportou que,
    depois da ronda 5.a, "nenhuma unidade alem do Ramdisk apareceu". A
    descoberta por montagem (`eolite_probe_child`/`eolite_probe_poll`/
    `eolite_drop_source` e o filtro de subparticoes) foi **removida** e o
    `eolite_scan_sources()` voltou a forma da 1.a implementacao (2026-12-02):
    RAM-disk, ambiente de trabalho e `/dev/c0d0..c0d3` `p0..p3` /
    `/dev/usb_diskN` `p0..p3`, com `access(F_OK)`. Resultado no QEMU:
    **`EOLITA: 18 FONTES`** (2 MINIX + 16 HD) e o painel Goto outra vez com
    `HD c0d0p0 ... HD c0d3p3`;
  * **sonda instrumentada na pagina inicial (§35.2)**: um filho com
    `alarm(20)` mede cada fonte (tipo da entrada em `/dev`, errno do `open`,
    `gfat_mount`, `gntfs_mount`), escreve o relatorio em
    `/tmp/girotron-sonda-volumes.txt` e o pai (sem I/O de dispositivo) desenha
    as linhas `SONDA ...`: resumo + 3 detalhes, as fontes que **montam**
    primeiro. Se nada monta, repete a medicao 30 s depois (ate 3 vezes). O
    `eolite_verify_volumes()` deixou de abrir dispositivos no processo do
    desktop.
* **ronda 7.a (2026-12-11, `USB-ERROS-E-RESOLUCOES.md` §36)**: o operador viu
    no PC real a linha verde com `... OPEN ERRO 6 ...` e o desktop a congelar,
    e mandou repor o `eolite_device_probe()`. Ele voltou (filho com `alarm` +
    `SIGKILL`, limite de **1,2 s**, `open` no pai so no modo que a sonda provou),
    tanto em `eolite_open_source()` como no `F8`. A linha `VOLUMES:` passou a
    mostrar **so** os volumes que montam (sem nada montado:
    `VOLUMES: nenhum volume montou (ver linha SONDA)`) e a razao de cada falha
    aparece no Eolita e nas linhas `SONDA ... (sem driver neste no)`;
* **ronda 7.b (2026-12-11, `USB-ERROS-E-RESOLUCOES.md` §37)**: o operador mandou
    trabalhar no controlador SATA do HP (FCH AMD). O `ahci` passou a filtrar e a
    **inventariar** os dispositivos PCI visiveis (id + classe) no registo de
    arranque, deixou de fazer `panic` quando nao encontra controlador, diz por
    que falha o ABAR e ganhou o **handoff BIOS->OS** (BOHC, AHCI 1.3.1) que
    alguns BIOS AMD exigem antes do reset; a ACL `pci class` do servico `ahci`
    no `/etc/system.conf` passou a incluir `1/6`, `1/1` e `1/4` para o driver
    **ver** um FCH em modo IDE/RAID e o recusar com a razao escrita;
* O `BOOT`, o `KERNEL` e o `BOOT.CFG` sao os da linha v69 (sem PAE); so o
  `MOD06_MEMORY` muda.
* Validado no QEMU com `-device intel-hda -device hda-duplex`: codec detetado
  (`1af4/0022`, DAC nid 2, pin nid 3), `/dev/audio` e `/dev/mixer` criados,
  **audio a tocar** (som de 7,5 s: a janela mostra `0:01 / 0:07 (14%)`), volume a
  subir e a manter-se, **botoes de fechar/minimizar/maximizar a responder a
  cliques reais do rato**, cursor a mexer e relogio a andar.
* **Limitacao do QEMU (registada):** o `intel-hda`/`hda-duplex` emulado nao tem
  amplificadores, nao emula o codec Realtek/AMD do HP, o FCH AMD nem a Radeon
  R7. Alem disso, neste QEMU o MINIX **nao ve o disco**: a barra de estado diz
  `HDC: AGUARDANDO/SEM-DISCO | DISCO:AUSENTE`, a sonda de arranque da
  `open=ENXIO(6)` em **todas** as 16 particoes e o servico `ahci` tanto arranca
  (`ahci ativo (SATA)`) como falha com `exit=240` de uma vez para a outra (um
  `-device ich9-ahci` extra impede o SeaBIOS de arrancar da imagem). Logo, a
  prova de som audivel e de listagem das particoes FAT/NTFS tem de ser feita no
  **HP EliteDesk 705 G1**, onde o sistema arranca do proprio HD — e e para isso
  que a pagina inicial passa a mostrar a sonda (§35.2).
* FAT/NTFS: **igual a `girotron-15b-usb-controllers-20261124d.img`** — `/dev`
  com as mesmas 547 entradas (mesmos inodes e `/dev/MAKEDEV` de 12 342 B),
  `girotron_prepare_dev_nodes` no `rc.local` e `/etc/devmand/scripts/block`
  corrigido (ver `USB-ERROS-E-RESOLUCOES.md` §24.1 e §31.5).
* Documentacao do audio: **`som HD.md`** (driver, §3.10 e o *payload* do amp) e
  **`player.md`** (player). Eolita: `USB-ERROS-E-RESOLUCOES.md` §33, §34 (ronda
  5.a, revertida) e §35 (ronda 6.a, a atual).
* Reconstruir: `sh _tools/Make-HdaProductImage.sh <saida>` (depende de
  `_tools/Make-HdaNonpaeLibs.sh`, que tem de correr **antes** para recompilar
  `libsys`/`libchardriver`/`libaudiodriver` com a ABI non-PAE e com o fallback
  `GIROTRON_DMA_FALLBACK` do `alloc_contig`).

## 1. Imagem de referencia (a que funciona no PC real)

```
_tools/downloads/girotron-15b-kbd-mouse-fix.img
295 698 432 B
sha256 479b47fa8d7d12b1827152f97e6599f2b91f9d7db7770fce93f67a885877cf74
```

* **SEM PAE** (kernel/servicos da linha 15b; nada de PAE nesta linha).
* Teclado/rato do PC real: **funcionam em OHCI**. As opcoes de arranque da
  entrada 1 sao `girotron_usb_controller=ehci+ohci,girotron_usb_legacy=1`:
  o EHCI entrega os dispositivos full/low-speed ao companheiro OHCI e o
  `girotron_usb_legacy=1` evita que o BIOS os segure. Confirmado no
  HP EliteDesk 705 G1 (ver USB-ERROS-E-RESOLUCOES.md §21).
* Base: `girotron-15b-kbd-mouse-fix-BOOTok-soOHCI-semPAE.img`
  (`_tools/downloads/`) — **nao alterar nem apagar**: e a origem da linha.
* Unica alteracao: o `MOD06_MEMORY` (ramroot MFS), via
  `Patch-GiroTron-MemoryModule.py`. O `BOOT`, o `KERNEL` e o `BOOT.CFG`
  sao os da base.

### 1.1 Conteudo do ramroot da imagem de referencia

| caminho | inode | tamanho | origem |
|---|---|---|---|
| `/usr/bin/girotron` | 891 | 663 469 B | `minix/commands/girotron` (Eolita com lista fixa + sonda de volumes em processo filho, pastas do ramdisk no fundo, console com 2 linhas, reinicio via script, som com barra de volume) |
| `/etc/girotron-netinit` | 663 | 12 069 B | `minix/releasetools/girotron-netinit.sh` (PCI em maiusculas + prova de conectividade por ping) |
| `/usr/etc/rc.local` | — | 101 389 B | `minix/releasetools/girotron-15b-rc.local` (copia do rc do ramroot + `girotron_prepare_dev_nodes`/MAKEDEV + rede automatica opcional) |
| `/etc/devmand/scripts/block` | 640 | — | `minix/releasetools/girotron-devmadm-block.sh` (rmdir antes do mknod) |
| `/service/fb` | 706 | 77 586 B | **o da base, intacto** (nao substituir: ver §2) |
| `/var/run/...` | — | — | gerado no arranque |

### 1.2 Trabalho em curso, NAO incluido nesta imagem

| caminho | estado | notas |
|---|---|---|
| `minix/drivers/audio/hdaudio/` | compila, arranca, nao mapeia MMIO | driver HDA/Azalia novo (`hdaudio.c`/`hdaudio.h`/`Makefile`). Ver `USB-ERROS-E-RESOLUCOES.md` §28: o perfil de servico correto vai em `/etc/system.conf.d/hdaudio` (o `parse_config` procura `/etc/system.conf.d/<nome-do-binario>` antes do `system.conf` global); com ele o `SYS_PRIV_ADD_MEM` responde OK mas o range nao fica consultavel e o VM recusa o BAR0. Vias: investigar o kernel em uso ou incluir o driver na boot image. |
| `_tools/Make-HdaServiceConf.py` | ferramenta | escreve `/etc/system.conf.d/<nome>` (PRIVCTL/UMAP/IRQCTL/DEVIO + `vm BASIC` + `pci device`) — forma correta de declarar as permissoes |
| `_tools/Make-HdaTestRc.py` | ferramenta | `rc.local` de diagnostico: arranca o driver depois do `pci` e despeja o log |
| `_tools/Add-HdaSystemConf.py` | ferramenta | alternativa ao anterior, mas no `system.conf` global |
| `_tools/Make-HdaBootScript.py` | ferramenta | deriva o script de arranque QEMU com `-device intel-hda -device hda-duplex` |
| `_tools/Extract-GiroTron-IsoFile.py` | ferramenta | lista/extrai ficheiros da parte ISO da imagem (confirma o kernel em uso) |
| `_tools/Make-HdaGlobalConfImage.sh` | ferramenta | monta a imagem de diagnostico do driver |

Para integrar o driver na árvore de origem é preciso acrescentar
`SUBDIR+= hdaudio` ao `minix/drivers/audio/Makefile` do upstream (o ficheiro
não faz parte deste repositório, que só versiona os módulos alterados).

## 2. Regras da linha (nao violar)

1. **Nao substituir o `/service/fb`** por um build atual: o `fb` novo faz
   `panic: pci_init: unable to obtain label for 'pci'` porque esta imagem nao
   arranca o servico `pci`. O `/service/fb` da base implementa apenas
   `FBIOPUT_VSCREENINFO` (0x80605602) e `FBIOPAN_DISPLAY` (0x80605604);
   o desktop obtem a geometria por PUT (ver §3).
2. **Nao mexer no `BOOT.CFG`** da base sem necessidade explicita (a entrada 1
   ja tem as opcoes OHCI corretas). Diagnostico usa `cttyline=1` numa copia.
3. Compilar sempre com o toolchain/destdir **nao-PAE**
   (`/root/obj.i386/...`) — e o que corresponde a esta base.
4. Manter o inventario deste documento atualizado a cada imagem nova.

## 3. Receita de reconstrucao (passo a passo)

```sh
# 0) fontes (WSL)
cp minix/commands/girotron/girotron_desktop.c \
   /root/minix-src/minix/commands/girotron/girotron_desktop.c
cd /root/minix-src/minix/commands/girotron && rm -f girotron_desktop.o girotron
ARCH=i386 OBJ=/root/obj.i386 \
  CROSS_TOOLS=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin \
  DESTDIR=/root/obj.i386/destdir.i386 \
  /root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin/nbmake-i386 -B all install

# 1) extrair o ramroot da base (uma vez)
_tools/Patch-GiroTron-MemoryModule.py --extract \
  _tools/downloads/girotron-15b-kbd-mouse-fix-BOOTok-soOHCI-semPAE.img /tmp/15b-root.mfs

# 2) trocar ficheiros dentro do ramroot
python3 _tools/Patch-GiroTron-RamRootFile.py --replace /tmp/15b-root.mfs \
  usr/bin/girotron /root/obj.i386/destdir.i386/usr/bin/girotron /tmp/root-novo.mfs
python3 _tools/Patch-GiroTron-RamRootFile.py --replace /tmp/root-novo.mfs \
  etc/girotron-netinit minix/releasetools/girotron-netinit.sh /tmp/root-novo2.mfs
python3 _tools/Patch-GiroTron-RamRootFile.py --replace /tmp/root-novo2.mfs \
  etc/devmand/scripts/block minix/releasetools/girotron-devmadm-block.sh \
  /tmp/root-novo3.mfs
python3 _tools/Patch-GiroTron-RamRootFile.py --replace /tmp/root-novo3.mfs \
  usr/etc/rc.local minix/releasetools/girotron-15b-rc.local /tmp/root-novo4.mfs

# 3) injetar o ramroot na imagem (modulo MOD06_MEMORY, zlib nivel 9)
python3 _tools/Patch-GiroTron-MemoryModule.py --replace \
  _tools/downloads/girotron-15b-kbd-mouse-fix-BOOTok-soOHCI-semPAE.img \
  /tmp/root-novo.mfs _tools/downloads/girotron-15b-kbd-mouse-fix.img

# 4) validar em QEMU (perfil HP EliteDesk 705 G1) com capturas
MENU_WAIT=170 BOOT_WAIT=0 CLOCK_GAP=65 \
  timeout 250 sh _tools/Run-GiroTron-WSL-Boot-Test.sh <imagem> <marca>
#    -> _tools/test-results/<marca>-s1..s3.ppm  (s1 != s2 != s3 = interface viva)
```

## 4. Ferramentas (todas em `_tools/`)

| ferramenta | para que serve |
|---|---|
| `Patch-GiroTron-MemoryModule.py` | `--info/--extract/--replace` do modulo MOD06 (ramroot MFS) |
| `Patch-GiroTron-RamRootFile.py` | `--info/--dump/--replace` de ficheiros dentro do MFS (blocos 4 KiB, zmap) |
| `Set-GiroTron-Boot-Options.py` | altera as opcoes de uma entrada do menu (ex. `cttyline=1`) |
| `Dump-GiroTron-BootConfig.py` | le as entradas e opcoes do `BOOT.CFG` |
| `Run-GiroTron-WSL-Boot-Test.sh` | arranca o QEMU visivel (SDL) com o perfil do alvo e tira capturas |
| `Run-GiroTron-QEMU-Image.py` | idem no Windows (KVM com recurso a TCG) |
| `ppm_to_png.py` | converte as capturas para PNG |
| `List-GiroTron-RamRoot.py` | lista recursivamente o MFS (arvore de `/dev`, `/service`, `/etc`) |
| `Create-GiroTron-Fat-Disk.py` | disco de teste MBR+FAT32 (`mkfs.vfat --offset`) |
| `Make-GiroTron-Data-Disks.sh` | disco de teste MBR com **PS1 (FAT32)** e **PS2 (NTFS)** preenchidos |
| `Test-GiroTron-Eolita-FatNtfs.py` | abre o Eolita no QEMU, percorre as unidades com as setas, monta com ENTER e guarda capturas + recortes do painel (`FIRST=7 LAST=8` = PS1/PS2 do disco extra) |
| `Capture-GiroTron-Sonda-Screen.py` | arranca o QEMU e captura a pagina inicial (linhas `EOLITA:`/`VOLUMES:`/`SONDA`) e as unidades do Eolita, para leitura sem OCR; aceita um **prefixo** (`probe`, `final`) e recorta a lista onde aparece a razao da unidade que nao abriu |
| `Crop-GiroTron-Ppm.py` | recorta uma caixa de uma captura PPM (`X0 Y0 X1 Y1`) e escreve PPM+PNG: le-se o texto do ecra sem OCR |
| `Patch-GiroTron-AhciAcl.py` | alarga no `system.conf` a ACL `pci class` do servico `ahci` (1/6/1, 1/6, 1/1, 1/4) |
| `Build-GiroTron-AhciDriver.sh` | compila o driver `ahci` do projeto com os cross tools (`-Werror`) |
| `Make-AhciAmdImage.sh` | monta a imagem com o driver `ahci` novo + a ACL alargada |
| `Make-EolitaDevScanImage.sh` | monta a imagem com o Eolita novo + o script `block` do devmand em LF (guarda de CRLF) |
| `Check-GiroTron-CrlfScripts.py` | lista shebangs com CRLF (um script CRLF nunca corre no MINIX) |
| `Capture-GiroTron-FatSources.py` + `.sh` | le o ecra do Eolita com o disco PS1/PS2 no IDE, no AHCI ou como pendrive USB; com `--dump-ram=` despeja a RAM do guest por **QMP** e imprime o rasto `GT_LOOP` do ciclo do desktop |
| `Dump-GiroTron-Guest-Ram.py` | despeja a RAM de um ensaio a correr (QMP) e resume o rasto `GT_LOOP`, `GiroTron Desktop:` e `sonda-eolite:` |
| `Check-GiroTron-Capture-Changes.py` | compara a primeira e a ultima captura de um ensaio: ecra parado = interface presa |
| `Check-GiroTron-CrlfScripts.py` | guarda de regressao: nenhum script `.sh` do projeto pode ter shebang/fim de linha CRLF |
| `Make-EolitaNoScanImage.sh` | monta a imagem da opcao 4 do §40: Eolita novo + `block` em LF com 5 nos + `rc.local` com `girotron_boot_usb_probe=no`, e verifica os hashes do que ficou na RAM-root |
| `Make-EolitaDevScanImage.sh` | versao anterior da mesma montagem (so Eolita + `block`), mantida para comparar rondas |
| `PpmToPng.py` | converte as capturas PPM em PNG (para ver/diff) |
| `Check-GiroTron-Qemu-Screen.py` | captura avulsa do ecra do QEMU em execucao (monitor) |
| `Run-GiroTron-WSL-Boot-Test-HD.sh` | QEMU com disco (AHCI/IDE/USB) e NIC + capturas |
| `Run-GiroTron-QEMU-Image.py --net-model e1000` | NIC emulada para validar o netinit |
| `tmp_scan_fbioctl.py` | varrimento de numeros de ioctl do fb num binario (diagnostico) |

## 5. Linha historica (para nao misturar)

| imagem | base | PAE | notas |
|---|---|---|---|
| `girotron-15b-kbd-mouse-fix-BOOTok-soOHCI-semPAE.img` | 15b | nao | teclado/rato OK no PC real (OHCI) |
| `girotron-pae-v15-15b-usb.img` | 15b | **sim** | linha PAE (separada!) |
| `girotron-pae-v106-v69-avx.img` | v69 | **sim** | AVX ativo (linha separada) |
| `girotron-15b-kbd-mouse-fix.img` | 15b | **nao** | Eolita novo + fb tolerante (base do §0) |
| `girotron-15b-audio-hda.img` | 15b | nao | + audio HDA, Player, som de abertura e Eolita da ronda 5.a (§32-§34) |
| `girotron-15b-eolita-sonda.img` | 15b | nao | ronda 6.a (substituida): Eolita com a lista da 1.a implementacao + sonda na pagina inicial, **sem** a protecao do `open` (§35) |
| `girotron-15b-eolita-probe.img` | 15b | nao | ronda 7.a: `eolite_device_probe()` de volta (1,2 s), linha `VOLUMES:` so com o que monta (§36) |
| `girotron-15b-ahci-amd.img` | 15b | **sim** | **linha atual (revertida em 2026-12-12)**: teclado e rato funcionam (medido com o pendrive ligado: o relogio da barra avanca). O Eolita ve so a RAM-disk porque o script `block` do devmand esta avariado no ramroot (§38, §39) |
| `girotron-15b-eolita-devscan.img` | 15b | nao | **experimental, NAO entregar**: Eolita descobre os pendrives reais e o script `block` esta em LF, mas com o pendrive ligado a interface prende-se (devman sem responder durante `block up`/`down` e o varrimento HDC do rc) (§38.5, §39) |
| `girotron-15b-eolita-kbd-fix.img` | 15b | nao | **experimental, NAO entregar**: igual a anterior com o ciclo principal sem I/O de /dev (censo da sonda); a interface continua a prender no laboratorio com o pendrive (§39) |
| `girotron-15b-block5.img` | 15b | nao | **experimental**: `ahci-amd` + Eolita que descobre `/dev` no filho + script `block` com 5 nos por dispositivo (21 -> 5). Prende com o pendrive por causa do varrimento USB do `rc` (§40) |
| `girotron-15b-block5tr2.img` | 15b | nao | **experimental (com rastos)**: a `block5` com `GT_LOOP` em todos os caminhos do `select`, `reopen input`, `loop exited` e contador no boot-log; e' a imagem que produziu o diagnostico do §40 |
| `girotron-15b-eolita-noscan.img` | 15b | nao | **experimental (opcao 4 do §40/§41; rondas §44.12+§45)**: `ahci-amd` + Eolita que descobre /dev no filho e so' anuncia particoes HD que montam (§45), teto de fontes 40->64, sonda que nao abre o USB, `block` a funcionar, `rc.local` com `girotron_boot_usb_probe=no` e com `start_ahci_service` restaurado ao molde do estado de arte (§8 de `AHCI-E-EOLITA.md`): `at_wini` le -> fica; nao le -> `ahci` por omissao, so' fica dono se `c0d0p0` abrir, senao devolve o no' ao `at_wini`. Medido em laboratorio: contentor de Unidades sem linhas HD ENXIO (2 fontes), relogio/teclas vivos. sha256 `02c13e9d...` (Eolita `9c0e103a...`, `rc` `10bf8f89...`, driver `ahci` `3a6417d0...` com a correção ABI §46; ronda §47: arranque só com o disco interno — `auto-usb0`→`/dev/c0d0`, `start_ahci_service` sem sondas `dd` bloqueantes, `girotron_hdc` fora do boot; Eolita com retries 20s×45 e USB só no F5). Validado no QEMU `hd3` (perfil HP, PS1/PS2 em `ahci.1`): `EOLITA: 4 FONTES ... HD C0D1P0 HD C0D1P1` e `VOLUMES: HD C0D1P0: FAT32 OK | HD C0D1P1: NTFS OK`, desktop vivo (iter 400->800, relógio a subir) e teclado (TAB moveu o foco do dock). Ensaio no HP real pendente.; linhas da familia §44.12: `d70481bb...`/`35ba3155...`/`33d0d233...` |

> As linhas PAE usam outro `KERNEL`/`BOOT`; **nunca** misturar com a linha 15b
> semPAE. A linha 15b so muda o `MOD06_MEMORY`.
---

## AVISO CRÍTICO: `rc.local` das imagens (REGRA, 2026-12-14)

**O `rc.local` da RAM-root tem de ser, SEM EXCEPÇÃO, o da
`girotron-15b-eolita-noscan.img`** — `usr/etc/rc.local`, **109963 bytes**,
sha256 `10bf8f898e462fd3…` (verificado à parte com
`python3 _tools/tmp-dumpfile.py <root.mfs> usr/etc/rc.local /tmp/rc.local`).
É **este** o `rc` que monta as **partições reais do HD do HP EliteDesk 705 G1**.

**Qualquer alteração indevida que misture outro `rc` mais fraco quebra a montagem
das partições do HD real.** Já aconteceu: o agente substituiu o `rc.local` pelo
do projeto (`minix/releasetools/girotron_x86.rc`, **106106 bytes**, sha
`c92e5576…`) na montagem e **as unidades do HD desapareceram do Eolita**.

Regras obrigatórias:
- **NUNCA** substituir `usr/etc/rc.local` na camada llama2
  (`_tools/Make-Llama2Image.sh` não tem de o tocar).
- **NUNCA** acrescentar ao `rc` do arranque mounts novos (`procfs`, `devman`) nem
  subir `/service/devman` antes do `mount` — mexe no RS exactamente na fase em
  que o `at_wini`/`ahci` tomam o disco.
- **NUNCA** arrancar o `hdaudio` (ou outro serviço que morre) no arranque do
  desktop: coincide com a tomada do disco pelo `at_wini`/`ahci`.
- Antes de entregar: extrair o `rc.local` da imagem e confirmar **109963 bytes /
  sha `10bf8f898e462fd3…`**.---

## REGRA: som só DEPOIS de montar as partições (NUNCA no boot) — 2026-12-14

**O áudio só pode ser arrancado DEPOIS de as partições do HD estarem montadas.
NUNCA no arranque.** Arrancar o `hdaudio` (ou outro serviço de som) no arranque do
desktop coincide com a fase em que o `at_wini`/`ahci` tomam o disco e **parte as
unidades do HD real**.

Aplicação:
- `som_activate()`/o som é **a pedido** (clique/volume no desktop), depois do
  arranque e com as partições já montadas;
- **NUNCA** pôr som no `rc.local` nem no arranque do desktop;
- se o driver de som falhar, registar o estado em `/var/run/girotron-som.status`
  — não insistir nem reiniciar serviços de disco.---

## REGRA MASTER: LER o `.clinerules` ANTES de qualquer modificação no código — 2026-12-14

**LER o `.clinerules` INTEIRO antes de qualquer modificação no código.** Nenhuma
edição, build ou montagem de imagem começa sem rever o `.clinerules` e o
`INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`. Em especial:
- `rc.local` = o da `girotron-15b-eolita-noscan.img` (109963 B, sha `10bf8f898e462fd3…`) — misturar outro `rc` parte as partições do HD real;
- USB/PS2: `girotron_usb_controller=ohci` **sem** `girotron_usb_legacy` em todas as opções (teclado/rato independentes da seleção);
- **som só depois de montar as partições** (nunca no boot);
- **rede a pedido** (`girotron-netinit` monta o procfs + refresca o `pci`, fora do arranque).