# GiroTron para MINIX 3.3.0

> **Girotron: um sistema dedicado e indepotente para criar e treinar IAs**
> (descrição do autor do projecto)

Ambiente de trabalho (**desktop**) experimental para **MINIX 3.3.0**, com
kernel modificado, drivers próprios, servidores de espaço de utilizador e um
conjunto de utilitários escritos para este projecto (explorador de ficheiros
FAT32/NTFS, motor de IA, rede a pedido, sonda de diagnóstico, gestor de
pacotes, leitor de áudio).

Corre a partir de **uma imagem de arranque única** (ISO híbrida com módulos do
kernel + RAM-root de 320 MiB) montada pelos scripts de `_tools/`.

># Os 4 Grandes Diferenciais do Girotron
•	IA como Chamada ao Sistema (SYS_AI): No Linux ou Windows, rodar um modelo exige passar por várias camadas de abstração (Python → bibliotecas C++ → driver → kernel). No GiroTron, o próprio kernel expõe arenas de memória e despacho automático para instruções AVX/FMA direto para o motor Mamba/SSM e Llama2, reduzindo drasticamente a latência de CPU.
•	Memória Associativa Nativa (HDC/SDM): Em vez de depender de bancos de dados vetoriais pesados instalados à parte, o sistema possui um serviço próprio (/service/girotron) que troca blocos de 40 bytes via IPC e grava em disco com journal, permitindo que a IA "lembre" contextos mesmo após reiniciar a máquina.
•	Zero Bloqueio e Previsibilidade: Sistemas modernos (especialmente o Windows >10) sofrem com processos em segundo plano, atualizações e travamentos de I/O que roubam ciclos de CPU. O GiroTron roda inteiro numa RAM-root de 320 MiB, mantém a rede fisicamente desativada até que você peça (GIROTRON_NET_REQUEST=1) e usa flush diferencial no framebuffer para garantir que a interface nunca congele durante treinos ou inferências.
•	Autonomia sobre o MINIX Base: Diferente do MINIX 3.3.0 padrão — que carece de instruções vetoriais modernas (AVX/XSAVE), suporte multiprogramação robusto e ferramentas atualizadas —, o GiroTron aplica 203 patches ao kernel e reescreve utilitários críticos do zero (como cliente HTTP, descompressor INFLATE sem zlib, driver AHCI, áudio HDA e acesso cru a partições FAT32/NTFS). [1]
O ponto de atenção (Trade-off): Enquanto Linux e Windows oferecem suporte massivo a GPUs dedicadas (NVIDIA CUDA, AMD ROCm) e milhões de softwares prontos, o GiroTron é um sistema experimental focado em CPU (AVX/escalar) e pesquisa de baixo nível, onde você tem controle absoluto sobre cada byte entre o hardware e o modelo de IA.

># GiroTron OS Características
Status da IA:  Nativa no Kernel (SYS_AI) e serviços de IPC.
Arquitetura: Microkernel modificado (SMP até 4 vCPU, AVX/XSAVE).
Uso de RAM: RAM-root de 320 MiB (sistema todo na memória).
Memória de Contexto: Vetorial persistente (HDC/SDM) nativa com journal.
Interface Gráfica: Desktop próprio em Framebuffer sem bloqueio de I/O.
Rede e Privacidade: Desligada por padrão (só liga sob demanda explícita).
Acesso a Disco Direto em espaço de usuário (Eolita para FAT32/NTFS).

| | |
|---|---|
| Linha do projecto | **15b sem-PAE + SMP + llama2 + menu 1..7** |
| Imagem entregável (S61) | `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` |
| Tamanho / SHA-256 | 396 361 728 B / `0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119` |
| Alvo de teste | HP EliteDesk 705 G1 (BIOS de 2014, Radeon R7, Broadcom BCM5762 `14e4:1687`) |
| README histórico anterior | [`docs/HISTORICO-README-ANTERIOR.md`](docs/HISTORICO-README-ANTERIOR.md) |

> As imagens `.img` **não** estão versionadas neste repositório (ver
> [Artefactos](#artefactos-não-versionados)): são reconstruíveis a partir do
> código e dos builders aqui presentes.

## Índice

- [Recursos extras implementados no MINIX](#recursos-extras-implementados-no-minix)
  - [1. Kernel e arranque](#1-kernel-e-arranque)
  - [2. Desktop GiroTron](#2-desktop-girotron)
  - [3. Eolita — explorador FAT32 / NTFS / MINIX](#3-eolita--explorador-fat32--ntfs--minix)
  - [4. MINIXAI — motor Mamba/SSM e cluster Master/Slave](#4-minixai--motor-mambassm-e-cluster-masterslave)
  - [5. Utilitário IA — llama2/TinyChat e contexto HDC](#5-utilitário-ia--llama2tinychat-e-contexto-hdc)
  - [6. HDC/SDM — memória vectorial e persistência](#6-hdcsdm--memória-vectorial-e-persistência)
  - [7. Rede e internet a pedido](#7-rede-e-internet-a-pedido)
  - [8. Sonda de diagnóstico](#8-sonda-de-diagnóstico)
  - [9. pkgin — gestor de pacotes](#9-pkgin--gestor-de-pacotes)
  - [10. Áudio — hdaudio + player](#10-áudio--hdaudio--player)
  - [11. USB, teclado e rato](#11-usb-teclado-e-rato)
  - [12. Disco, AHCI e partições do HP](#12-disco-ahci-e-partições-do-hp)
  - [13. Senha de arranque, monitor/VBE e menu](#13-senha-de-arranque-monitorvbe-e-menu)
  - [14. Utilitários de arranque e diagnóstico](#14-utilitários-de-arranque-e-diagnóstico)
- [Estrutura do repositório](#estrutura-do-repositório)
- [Como montar a imagem](#como-montar-a-imagem)
- [Como correr no QEMU](#como-correr-no-qemu)
- [Comandos personalizados](#comandos-personalizados)
- [Documentação](#documentação)
- [Artefactos não versionados](#artefactos-não-versionados)
- [Regras de ouro do projecto](#regras-de-ouro-do-projecto)

---

## Recursos extras implementados no MINIX

Tudo o que está abaixo é código **deste projecto** (não vem do MINIX 3.3.0
original): fontes em `minix/`, patches em `minix/patches/`, scripts de montagem
em `minix/releasetools/` e `_tools/`.

### 1. Kernel e arranque

| Recurso | Onde | O que faz |
|---|---|---|
| **SMP** | `minix/patches/` (linha 15b) | Kernel com até 4 vCPU (APs acordadas por IPI); KERNEL 215 320 B. |
| **Sem PAE** | linha 15b | Paging de 32 bits (4 GiB); `MOD09_VM` 125 200 B, `MOD05_VFS` 190 895 B. |
| **AVX/XSAVE** | `minix/patches/minix-3.3.0-*-avx*`, `avx.md` | Habilitação de `XSAVE`/`AVX` no kernel para os kernels de IA (`kernels_avx.c`). |
| **`SYS_AI`** | `minix/include/minix/minixai.h` | Nova chamada ao sistema que expõe as arenas e as sub-funções do motor de IA ao espaço de utilizador. |
| **Sem logotipo no arranque** | `minix/kernel/main.c` (`announce()`) | O kernel imprime só `PAE K: announce (sem logo)`; as linhas "MINIX 3.3.0 ... Copyright" foram removidas. |
| **RAM-root de 320 MiB** | `MOD06_MEMORY` (~85 MB comprimido) | A raiz de ficheiros inteira vive em memória; o disco só é preciso para o modelo de IA e para os dados do utilizador. |
| **Menu de arranque 1..7** | `BOOT.CFG` (`menu=`) + `sys/arch/i386/stand/lib/bootmenu.c` | 7 opções: GiroTron VBE, USB forçado UHCI/OHCI/EHCI/xHCI, Shell MINIX e **Pular boot** (`nextboot`, INT 0x18 + reset forçado). |
| **`nextboot`** | `sys/arch/i386/stand/lib/biosnextboot.S` | Passa a vez ao BIOS (`int $0x18`); se o BIOS não honrar, força o reset (8042 `0x64`/`0xFE` ou `ljmp FFFF:0000`). |
| **VBE antes do kernel** | `sys/arch/i386/stand/lib/vbe.c` + `minix/drivers/video/fb/fb.c` | O modo gráfico é pedido pelo monitor de arranque (`vesa 1024x768x32`) e o framebuffer é exposto em `/dev/fb0`; o texto do kernel fica no VGA, não no framebuffer. |
| **Senha de arranque (LBA 2)** | `sys/arch/i386/stand/lib/` + `girotron_desktop.c` (`senha`) | Registo no LBA 2 (3..8/USB como alternativa) com **SHA-256**; pedida pelo monitor antes do menu 1..7; `senha limpar` apaga-a. |
| **`girotron_*` na linha de comando do kernel** | `BOOT.CFG` | `girotron_hdc`, `girotron_hdc_raw_device`, `girotron_usb_experimental`, `girotron_usb_controller`, `girotron_usb_legacy`, `girotron_console_login`. |

### 2. Desktop GiroTron

Fonte: `minix/commands/girotron/girotron_desktop.c` (~873 kB), binário
`/usr/bin/girotron --desktop` na RAM-root. Requer framebuffer VBE 32 bpp,
`/dev/fb0`, `/dev/kbdmux` e `/dev/mousemux`.

* **Catálogo de aplicações** (dock de letras A–Z, ordenado por uso,
  `/var/run/girotron-dock-usage`):
  `GiroTron` (início), `Memoria HDC`, `Eolita (Ficheiros)`, `Terminal`,
  `Persistencia HDC`, `Player de audio`, `Utilitario IA`,
  `Gerenciador de Status`, `Gerenciador de Processos`,
  `Associacoes de ficheiros`, `Shell`.
* **Barra superior** com relógio (batimento por `select()`, não por `time()`,
  para máquinas sem RTC), resolução actual, ícone de rede, ícone de som, ícone
  de IA e botão do modal de reinício.
* **Janelas** móveis com fechar/minimizar/maximizar, foco, **ALT+TAB**
  (`INTERFACE-DOCK-ALT-TAB.md`) e desenho por flush diferencial do
  framebuffer (só redesenha as linhas sujas).
* **Modais**: drivers/PCI, configuração de internet (DHCP ou estático),
  monitor/VBE (com gravação do `BOOT.CFG` e reinício), senha, reiniciar/apagar.
* **Vigia do ciclo** (`vigia: iter/s=20 loop_max=... draw_max=...`) gravado em
  `/var/run/girotron-boot.log` — a interface nunca espera por I/O de
  dispositivo: tudo o que pode bloquear vai para um filho ou para um ficheiro
  de estado.
* **Estado de todos os serviços** publicado em `/var/run/girotron-*.status` e
  lido pelo Gerenciador de Status (uma leitura ao abrir + F5).

### 3. Eolita — explorador FAT32 / NTFS / MINIX

Fontes: `minix/commands/girotron/girotron_fat.c` (91 kB),
`girotron_ntfs.c` (150 kB), `girotron.c` (35 kB) — bibliotecas de sistema de
ficheiros em espaço de utilizador, sem driver de kernel.

* **FAT32**: leitura, listagem, escrita, truncagem, criação e remoção de
  ficheiros/pastas (base do modelo de IA e da persistência).
* **NTFS**: leitura (só leitura) com as regras do driver NTFS do KolibriOS
  (namespace DOS 8.3, registos de sistema).
* **MINIX (mfs/pfs)**: leitura pela montagem normal.
* **Montagem automática das partições do HD** (`/dev/c0d0p0..3`,
  `/dev/c0d1p0..3`, `/dev/usb_diskN`) feita pelo `rc.local` + `ahci`.
* **Visualizador** de texto e de imagens (JPEG incluído) e **F11** para gravar
  o clipboard em `sonda.md`.
* **Associações de ficheiros** (app própria, com foco e ícone).
* **Busca** ligada ao serviço HDC (`search`).

### 4. MINIXAI — motor Mamba/SSM e cluster Master/Slave

Fontes: `minix/lib/libminixai/`, `minix/servers/minixai/`,
`minix/usr.bin/minixai/`, `minix/include/minix/minixai.h`
(ver [`MINIXAI.md`](MINIXAI.md) e [`IA-SEM-MULTIPLICACAO.md`](IA-SEM-MULTIPLICACAO.md)).

* **Mamba / State Space Model linear**: `O(N)` por passo, sem matriz de
  atenção `O(N²)`; passo selectivo (Δ, B, C dependentes da entrada) e
  retropropagação com SGD.
* **Kernels duplos**: ANSI C (`kernels_scalar.c`) e AVX+FMA
  (`kernels_avx.c`), escolhidos por `CPUID`/`XGETBV` em `dispatch.c`.
* **`ai_netd`** (`/service/ai_netd`): daemon de rede em **TCP puro** que liga
  um **Master** a vários **Slaves** (porta 8080), com escrita directa nas
  arenas por `dst_offset` (sem `malloc` por pacote), treino distribuído por
  *data parallelism* e *ring all-reduce*.
* **Variante aditiva** (`IA-SEM-MULTIPLICACAO.md`): pesos ternários
  `{-1, 0, +1}` trocam multiplicações por somas e subtracções.
* **`/usr/bin/minixai`**: `simd | selftest | bench | train | kernel-test`.

### 5. Utilitário IA — llama2/TinyChat e contexto HDC

Fontes: `minix/commands/girotron_llm/` (ver [`LLAMA2-PORTE.md`](LLAMA2-PORTE.md)).
Binário independente `/usr/bin/girotron_llm` — a inferência **não** vive no
desktop; o desktop só lança o binário e fala com ele por FIFO.

* **Inferência llama2** (`run.c` do llama2.c, adaptado) com o modelo lido
  **directamente de uma partição FAT** (`girotron_fat`), com candidatas
  `/dev/c0d0p0..p3`, `/dev/c0d1p0..p3`, `/dev/usb_diskN`.
* **Modelo embutido na imagem**: FAT32 de 96 MiB (tipo `0x0C`, entrada 3 do
  MBR) com `TinyChat15M.bin` + `tokenizer.bin`.
* **Camada de atenção própria** (`girotron_attention.h`) com `gravity`
  (1.0 = idêntico ao original) e *entropy mask*.
* **Contexto HDC em três níveis** (`girotron_llm_hdc_context.h`):
  *working* / *episodic* / *semantic*.
* **Amostrador** (`girotron_llm_sampler.h`): `temperature`/`top-p` por gravity
  e desrupção por entropia.
* **Serviço + cliente por FIFO**: `/var/run/girotron-llm-req` /
  `/var/run/girotron-llm-resp`; comandos `serve`, `ask`, `status`, `daemon`.
* **Arranque tardio**: o serviço só é lançado quando o utilizador envia a
  primeira mensagem (muito depois de o `rc.local` montar as partições).

### 6. HDC/SDM — memória vectorial e persistência

Fontes: `minix/servers/girotron/` (`main.c`, `store.c`, `raw_device.c`,
`girotron_hdc_raw.c`, `girotron_hdc_region.c`),
`minix/include/minix/girotron_hdc*.h`, cliente `girotron_ipc_client.c`.

* **Serviço de memória vectorial** (`/service/girotron`): indexa texto,
  mantém índice HDC local, journal persistente e recuperação de registos após
  reinício do serviço.
* **IPC por blocos de 40 bytes** com o endpoint publicado em
  `/var/run/girotron-hdc.endpoint` (sem DS nem `safecopy`).
* **HDC cru** (`girotron_hdc_raw`, `girotron_hdc_region`): acesso ao disco do
  pendrive/HD por regiões, sem passar pelo sistema de ficheiros.
* **Comandos**: `learn <texto>` (memória de até 240 bytes), `recall`,
  `memstatus`, `scan`, `search`.
* **Gerenciador de Status / Processos** no desktop lêem os estados de todos os
  serviços.

### 7. Rede e internet a pedido

Fonte: `minix/releasetools/girotron-netinit.sh` (64 439 B, sha256
`aee6fd4b…`), instalado como `/etc/girotron-netinit` na RAM-root.
Documento próprio: [`docs/REDE-E-INTERNET.md`](docs/REDE-E-INTERNET.md).

* **A rede só arranca a pedido**: o `netinit` recusa qualquer activação sem
  `GIROTRON_NET_REQUEST=1` (desktop, botão INET, `inet`/`rede` no console ou no
  Shell) ou `GIROTRON_NET_TEST=1` (ensaio automático).
* **Cinco candidatos de driver** testados por ordem:
  `rtl8169`, `bcm5762` (Broadcom BCM5762 `14e4:1687`, do HP EliteDesk 705 G1),
  `rtl8139`, `e1000`, `virtio_net`.
* **`service up … -config /etc/system.conf.d/<driver>`** (um só `fopen`) e
  **verificação dupla** do arranque: saída do `service` sem `parse error` /
  `Invalid argument` **e** rasto `/var/run/girotron-<driver>.log` com
  `anunciado`.
* **`inet` + `hostaddr`** (DL_CONF) com retentativas; DHCP ou endereço
  estático (`/var/run/girotron-netcfg`).
* **Estados publicados** em `/var/run/girotron-net.status`:
  `A-LIGAR <passo>`, `CONFIGURADO driver=… ip=… internet=…`, `SEM-DRIVER`,
  `SEM-IP`, `DESATIVADA`; log em `/var/run/girotron-net.log` e eco no
  `/dev/tty00`.
* **`ai_netd`** (Master/Slave TCP 8080) só sobe quando há rede.
* **Diagnóstico**: `diagnostico_vfs` no estado `SEM-DRIVER` (verifica
  `/dev/null`, `/tmp`, `/var/run` e as linhas VM/VFS) — nas sondas do HP de
  2026-12-27 o `/dev/null` chegou a aparecer como **directório** (EINVAL do
  VM/VFS), o que explica falhas de `service` sem culpa do driver.

### 8. Sonda de diagnóstico

Fonte: `minix/commands/girotron_sonda/sonda.c` → `/usr/bin/sonda`.
Documento próprio: [`docs/SONDA.md`](docs/SONDA.md).

* **Só leitura de `/var/run`**: não abre dispositivos, não monta volumes, não
  lança processos, não espera (nem `sleep` nem `alarm`).
* **Três tabelas fixas** (nada é descoberto com `opendir`): estados
  (`*.status`), marcadores/PID do arranque (`stat` sem `kill()`) e registos
  (copiados pelo fim, com tecto por ficheiro e tecto global de 32 kB).
* **Relatório no clipboard** (`/var/run/girotron-clipboard.txt`, escrito em
  temporário + `rename`); o **F11** do Eolita grava-o em `sonda.md`, que o
  operador copia para um pendrive.
* **Classificação por `stat()`** antes de abrir: o FIFO
  `/var/run/girotron-usb.request` nunca é aberto (um `open()` ali bloqueava a
  interface).

### 9. pkgin — gestor de pacotes

Fontes: `minix/commands/girotron/girotron_pkg.c`, `girotron_http.c`
(HTTP sem TLS), `girotron_tar.c` (tar + base-256 GNU), `girotron_inflate.c`
(INFLATE/gzip próprio), `minix/commands/girotron_pkgin/`.

* `pkgin update` — descarrega o índice do repositório (`/etc/pkgin.conf`,
  `repositorio http://…`, `prefixo /usr/pkg`).
* `pkgin list [texto]`, `pkgin search <texto>`, `pkgin installed`.
* `pkgin install <nome>` — descarrega, descomprime (INFLATE próprio) e extrai
  (tar próprio) para `/usr/pkg`.
* `pkgin remove <nome>` — apaga o que o pacote instalou.
* Disponível no console do Eolita e no Shell (`pkgin`, `girotron_pkgin`).

### 10. Áudio — hdaudio + player

Fontes: `minix/drivers/audio/hdaudio/hdaudio.c` (51 kB), `player.c` (25 kB),
`minix/commands/girotron_player/`. Documentos: [`som HD.md`](som%20HD.md),
[`player.md`](player.md).

* **Driver HDA (Azalia/Intel HDA)** escrito para o MINIX 3.3.0: inicialização
  do controlador e do codec (AMD/Realtek do HP), `mixer`, `/dev/audio`.
* **`/usr/bin/player`**: toca WAV por `/dev/audio`, com volume por
  `/dev/mixer`; o desktop só escreve comandos num FIFO e lê o estado — nunca
  abre o dispositivo no ciclo da interface.
* **Som de abertura** (`_tools/sounds/girotron-startup.wav`) e app «Player de
  audio» no dock.
* **Regra do projecto**: o som **nunca** é arrancado no boot; só depois de as
  partições do HD estarem montadas (arrancar o `hdaudio` cedo coincide com a
  tomada do disco pelo `at_wini`/`ahci` e parte as unidades do HD real).

### 11. USB, teclado e rato

Fontes: `minix/drivers/usb/usbd/` (núcleo HCD, `ohci`, `uhci`, `ehci`, `xhci`,
`hcd_schedule.c`, `usbd_i386.c`), `usb_hid/`, `lib/libddekit/`.
Documentos: [`USB-ERROS-E-RESOLUCOES.md`](USB-ERROS-E-RESOLUCOES.md),
[`rc.md`](rc.md).

* **`usbd`** com os quatro HCD e um *scheduler* de URBs próprio; escolha do
  controlador por `girotron_usb_controller=…` (ex.: `ehci+ohci`).
* **`usb_hid`**: teclado e rato por interrupção (relatório de 10 ms), com
  `usb_keyboardN`/`usb_mouseN` e multiplexores `/dev/kbdmux`, `/dev/mousemux`.
* **`usb_disk`** (armazenamento em massa USB) e **`usbd` por DDEKit**
  (`libddekit`: `usb_client.c`, `usb_server.c`, `msg_queue.c`).
* **`girotron_usb_legacy=1`**: válvula explícita para o companheiro OHCI (sem
  ela, `ehci+ohci` não toma o OHCI).
* **`devmand`** (`minix/commands/devmand/main.c`, 30 kB): arranque assíncrono
  de drivers por classe PCI, com correspondência por especificidade e trace de
  despacho.

### 12. Disco, AHCI e partições do HP

Fontes: `minix/drivers/storage/ahci/ahci.c` (101 kB) + patches
`minix-3.3.0-blockdriver-*`. Documentos:
[`AHCI-E-EOLITA.md`](AHCI-E-EOLITA.md), [`EOLITA-FAT-NTFS.md`](EOLITA-FAT-NTFS.md).

* **`ahci`** corrigido para as partições do HD real do HP: descobre
  `/dev/c0d0p0..p3` (FAT32 `FATX` + NTFS), com `at_wini` como alternativa IDE.
* **`girotron_hdc_region` / `girotron_hdc_raw`**: leitura/escrita crua de
  regiões do disco (LBA) para o HDC e para o teste de FAT/NTFS.
* **Formatação e verificação** pelo Eolita (`corrigir`, `formate`).
* **Regra do projecto**: o `usr/etc/rc.local` da RAM-root tem de ser o da
  `girotron-15b-eolita-noscan.img` (109 963 B, sha `10bf8f89…`); é esse que
  monta as partições reais do HP. Ver [`rc.md`](rc.md).

### 13. Senha de arranque, monitor/VBE e menu

* **Senha no LBA 2** com SHA-256, pedida pelo **monitor** antes do menu 1..7
  (só o LBA 2 é lido); `senha <nova>` e `senha limpar` no Shell/console; o eco
  nunca mostra a senha.
* **Modal de monitor** no desktop: lista modos VBE, grava o `BOOT.CFG` no
  disco (em qualquer disco/pen) e reinicia; aceita 1366×768 e outras
  resoluções (corrigido o sentido do ioctl em `fb_query()`).
* **`BOOT.CFG`** com 7 entradas e 11 módulos (`mod01_ds` … `mod11_init`),
  cabendo num bloco ISO de 2048 B.

### 14. Utilitários de arranque e diagnóstico

| Binário | Fonte | O que faz |
|---|---|---|
| `/usr/bin/sonda` | `minix/commands/girotron_sonda/sonda.c` | Relatório de diagnóstico só-leitura (ver §8). |
| `/usr/bin/girotron_bootlog` | `minix/commands/girotron_bootlog.c` | Registo de arranque estruturado em `/var/run/girotron-boot.log`. |
| `/usr/bin/girotron_rawprobe` | `minix/commands/girotron_rawprobe.c` + `releasetools/girotron_rawprobe_rc.sh` | Sonda crua do disco (MBR/regiões) sem driver. |
| `/usr/bin/player` | `minix/commands/player/player.c` | Leitor de áudio WAV. |
| `/usr/bin/girotron` | `minix/commands/girotron/girotron.c` | Consola GiroTron (`scan`, `search`, `run`, `list`, `status`, `help`, `exit`) e `--desktop`. |
| `/usr/bin/girotron_llm` | `minix/commands/girotron_llm/` | Serviço/cliente de inferência llama2. |
| `/usr/bin/pkgin` | `minix/commands/girotron_pkgin/` | Gestor de pacotes. |
| `/usr/bin/minixai` | `minix/usr.bin/minixai/minixai.c` | Prova/treino do motor Mamba. |
| `/service/ai_netd` | `minix/servers/minixai/main.c` | Cluster Master/Slave TCP. |
| `/service/girotron` | `minix/servers/girotron/main.c` | Memória vectorial HDC. |
| `/etc/girotron-netinit` | `minix/releasetools/girotron-netinit.sh` | Activação da rede a pedido. |

---

## Estrutura do repositório

```
minix/                     fontes MINIX do GiroTron (o que e' nosso)
  commands/                girotron (Eolita + desktop), girotron_llm, girotron_sonda,
                           girotron_player, player, girotron_pkgin, devmand, bootlog, rawprobe
  drivers/                 audio/hdaudio, storage/ahci, usb/usbd, usb/usb_hid, video/fb
  include/minix/           girotron_hdc*.h, girotron_ipc.h, minixai.h
  lib/libminixai/          motor Mamba/SSM (kernels escalares e AVX)
  lib/libddekit/           USB por DDEKit (cliente/servidor)
  servers/                 girotron (HDC), minixai (ai_netd), minixai_kernel_test
  usr.bin/minixai/         ferramenta de prova/treino
  patches/                 203 patches sobre o MINIX 3.3.0 + apply-girotron-minix-patches.sh
  releasetools/            girotron-netinit.sh, girotron-15b-rc.local, scripts de arranque
  upstream-stand/          copias do monitor de arranque (boot/bootxx/mbr) para consulta
_tools/                    builders, utilitarios de imagem, ensaios e testes (2300+ ficheiros)
  tests/                   suite unittest (318 testes)
  qemu/                    perfil QEMU do HP EliteDesk 705 G1
  sounds/                  som de abertura
  downloads/               (NAO versionado) imagens .img
  test-results/            (NAO versionado) capturas .ppm e logs
  tmp-s*/                  ensaios por sessao (logs e cartoes de prova .png)
docs/                      documentos novos deste repositorio (comandos, sonda, rede, logs)
*.md                       documentos historicos do projecto (ver "Documentacao")
sys/, src/, tests/         copias de apoio do monitor de arranque e testes C
```

## Como montar a imagem

Pré-requisitos: **WSL (Ubuntu)**, o código-fonte do MINIX 3.3.0 em
`/root/minix-src` e a toolchain cruzada compilada em
`/root/minix-src/obj/tooldir.*` (`nbmake-i386`, `i586-elf32-minix-gcc`).

```sh
# 1. aplicar os patches do GiroTron ao MINIX 3.3.0 (PAE=0 -> linha 15b sem-PAE)
GIROTRON_PAE=0 GIROTRON_AVX=1 sh minix/patches/apply-girotron-minix-patches.sh /root/minix-src

# 2. compilar o kernel, os modulos e o espaco de utilizador
sh _tools/Build-GiroTron-15b-Final-Image.sh            # linha 15b (KERNEL/BOOT/MOD*)
sh Build-GiroTron-RAMRoot-Image.sh                     # RAM-root com os binarios do GiroTron

# 3. imagem final (menu 1..7 + modelo llama2 na FAT32 de 96 MiB)
sh _tools/Make-Llama2Image.sh
python3 _tools/tmp-menu7-patch.py                      # menu 1..7 no BOOT.CFG
sh _tools/Make-GiroTron-Llama2ModelFat.sh
python3 _tools/Add-GiroTron-Llama2ModelPartition.py
```

Os builders verificam o **SHA-256 da base** e recusam outra imagem (regra da
base única). O `BOOT.CFG` tem de caber num bloco ISO de 2048 B.

Para trocar **um** ficheiro da RAM-root numa imagem já montada (o que se faz
em quase todas as sessões de correcção):

```sh
python3 _tools/Patch-GiroTron-RamRootFile.py <imagem.img> etc/girotron-netinit \
        minix/releasetools/girotron-netinit.sh
```

## Como correr no QEMU

Perfil obrigatório do alvo (`_tools/qemu/` e `_tools/tmp-s61/run-qemu.ps1`):
máquina **q35/ICH9**, CPU **Opteron_G5** com 4 vCPU, 1 GiB de RAM, vídeo
**ati-vga** (Radeon R7), rede `e1000`, janela SDL visível, título
`Computador: X`.

```powershell
# exemplo (Windows, QEMU em WSL)
wsl.exe bash -lc 'cd /mnt/c/.../girotron-minix && sh _tools/Run-GiroTron-WSL-QEMU.sh'
```

## Comandos personalizados

Resumo (lista completa em
[`docs/COMANDOS-PERSONALIZADOS.md`](docs/COMANDOS-PERSONALIZADOS.md)):

* **Console do Eolita**: `ping`, `corrigir`/`scandisk`, `formate`/`format`,
  `inet`/`rede`, `senha`, `pkgin`, `sonda`, `eolita`/`explorador`,
  `start`/`run`/`shell <prog>`, `clear`/`cls`, `ls`/`dir`,
  `reboot`/`sair`.
* **Shell do desktop**: os mesmos mais `inet`/`rede` (com resposta imediata),
  `senha`, `ls`/`dir`, `clear`, `start/run/shell`, e os binários do sistema
  (`ls`, `cat`, `ps`, `df`, `netstat`, `ping`, `mount`, `umount`, `sync`…).
* **GiroTron (Eolita)**: `scan`, `search`, `run`, `list`, `status`, `help`,
  `exit`; memória HDC: `learn <texto>`, `recall`, `memstatus`.
* **pkgin**: `update`, `list`, `search`, `install`, `remove`, `installed`.
* **minixai**: `simd`, `selftest`, `bench`, `train`, `kernel-test`.
* **girotron_llm**: `serve`, `ask`, `status`, `daemon`.
* **Sonda**: `sonda` → relatório em `/var/run/girotron-clipboard.txt` (F11
  grava `sonda.md`).

## Documentação

Novos documentos (este repositório):

| Documento | Conteúdo |
|---|---|
| [`docs/COMANDOS-PERSONALIZADOS.md`](docs/COMANDOS-PERSONALIZADOS.md) | Todos os comandos, onde correm, o que escrevem em `/var/run`. |
| [`docs/SONDA.md`](docs/SONDA.md) | A sonda: o que lê, formato do relatório, como interpretar, logs reais. |
| [`docs/REDE-E-INTERNET.md`](docs/REDE-E-INTERNET.md) | `girotron-netinit`, drivers, DHCP, estados, histórico S44–S61, diagnóstico. |
| [`docs/COMPONENTES-MINIX.md`](docs/COMPONENTES-MINIX.md) | Mapa de ficheiros: kernel, drivers, servidores, bibliotecas, patches. |
| [`docs/MONTAGEM-DAS-IMAGENS.md`](docs/MONTAGEM-DAS-IMAGENS.md) | Builder, módulos, `BOOT.CFG`, regras, hashes das entregas. |
|| [`docs/LOGS/`](docs/LOGS/) | Sonda e logs reais do HP (2026-12-27). |
| [`docs/HISTORICO-DE-SESSOES.md`](docs/HISTORICO-DE-SESSOES.md) | Linha do tempo das sessões de correcção. |

Documentos históricos do projecto (na raiz): [`CONTINUAR-PROJETO.md`](CONTINUAR-PROJETO.md)
(diário completo), [`INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`](INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md)
(guia do arranque e do builder), [`PROCEDIMENTO-GERAL.md`](PROCEDIMENTO-GERAL.md)
(regras e evidências), [`limites.md`](limites.md), [`pae.md`](pae.md),
[`avx.md`](avx.md), [`MINIXAI.md`](MINIXAI.md), [`LLAMA2-PORTE.md`](LLAMA2-PORTE.md),
[`som HD.md`](som%20HD.md), [`player.md`](player.md),
[`EOLITA-FAT-NTFS.md`](EOLITA-FAT-NTFS.md), [`AHCI-E-EOLITA.md`](AHCI-E-EOLITA.md),
[`USB-ERROS-E-RESOLUCOES.md`](USB-ERROS-E-RESOLUCOES.md), [`rc.md`](rc.md),
[`marcos.md`](marcos.md), [`SONDA-ANALISE.md`](SONDA-ANALISE.md),
[`_tools/S44-DIAGNOSTICO-REDE.md`](_tools/S44-DIAGNOSTICO-REDE.md) (diário da rede, secções 1–27).

## Artefactos não versionados

| O que fica de fora | Tamanho | Porquê / como obter |
|---|---|---|
| `_tools/downloads/*.img` | 396 MB cada | Imagens de arranque. Reconstruir com os builders. A entrega S61 tem sha256 `0f8450da…`. |
| `*.mfs` | 320 MB cada | RAM-disks extraídos. Reconstruir com `_tools/Extract-GiroTron-RamRoot.py`. |
| `*.ppm` | ~6 GB | Capturas cruas do framebuffer. Converter com `_tools/ppm_to_png.py`. |
| `_tools/test-results/` | 10 GB | Saída dos ensaios automáticos. |
| `_tools/models/*.bin` | 116 MB | Modelos TinyChat/stories15M. |
| `_tools/tmp/`, ficheiros > 2 MB | ~1,7 GB | Ensaios antigos. |

A lista exacta está no `.gitignore` (o bloco «ficheiros > 2 MB» é gerado por
`_tools/tmp-upload-plan.py`).

## Regras de ouro do projecto

1. **Ler o `.clinerules` inteiro** antes de qualquer alteração.
2. **`rc.local` intocável**: o `usr/etc/rc.local` da RAM-root é o da
   `girotron-15b-eolita-noscan.img` (109 963 B, sha `10bf8f89…`).
3. **Som só depois de montar as partições** (nunca no boot).
4. **Rede só a pedido** (`GIROTRON_NET_REQUEST=1`).
5. **Nada bloqueia a interface**: `service up/down`, `open()` de
   dispositivos e `opendir` nunca entram no ciclo do desktop.
6. **Não misturar módulos de imagens diferentes**: seguir a linha 15b.
7. **Sem logotipo do kernel** no arranque.
8. **Evidência antes de conclusão**: sonda, logs e cartão de prova em PNG.



