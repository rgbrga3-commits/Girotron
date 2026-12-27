# Driver de som HDA (Azalia) do GiroTron — fontes, erros e soluções

Documento de trabalho sobre o driver **hdaudio** (Intel High Definition Audio /
Azalia) que foi escrito para o GiroTron MINIX 3.3.0, mais o caminho até ele
**tocar som de verdade** num HP EliteDesk 705 G1 (codec Intel ICH6/Realtek).

Estado: **funciona**. Validado no QEMU com o perfil do alvo
(`-machine q35 -device intel-hda -device hda-duplex`, 4 vCPU, 1 GiB, ati-vga):
codec `1af4/0022`, `/dev/audio` e `/dev/mixer` criados, serviço ativo e áudio
**a tocar** (barra de progresso do Player a avançar). Ver
`USB-ERROS-E-RESOLUCOES.md` §29 (driver) e §30 (player/som de abertura).

**Revalidado a 2026-12-17 na imagem ENTREGÁVEL**
(`girotron-15b-llama2-final-menu7-model.img`, sha256 `d4cac9ee…`, driver
`/service/hdaudio` `251fd622…`, 78 738 B) com o harnes
`_tools/tmp-audio-ram.py` (RAM do guest por QMP, sem teclado): o driver
**mapeia o BAR0, enumera o codec e deixa `/dev/audio` pronto** —
`ativo: 8086:293e codec 1af4:0022 dac nid 2 pin nid 3 stream 0 tag 1
(GCAP=4401 SDO=4)`. A causa de voltar a não haver som na imagem entregue foi
uma **regressão de construção** (§3.11), não o driver: o destdir tinha outra vez
bibliotecas PAE e o `Makefile` do driver nunca chegava à árvore de construção.

> O QEMU **não** emula o BIOS HP de 2014, o FCH AMD (`1022:780d`) nem a Radeon
> R7. O que aqui está provado é o protocolo HDA e o caminho MINIX (VFS →
> `libchardriver` → `audio_fw` → corrente DMA → codec emulado). No ferro real
> falta confirmar o codec Realtek e o FCH AMD — o driver aceita ambos
> (`pci device 1022:780d`, `1022:781d` no perfil de serviço) e o §7 tem o
> procedimento de teste no HP.

---

## 1. Onde está tudo

| Ficheiro | O que é |
|---|---|
| `minix/drivers/audio/hdaudio/hdaudio.c` | o driver (HDA + `drv_*` + `/dev/audio` e `/dev/mixer`) |
| `minix/drivers/audio/hdaudio/hdaudio.h` | registos, verbos e estruturas do protocolo |
| `minix/drivers/audio/hdaudio/Makefile` | `SRCS=hdaudio.c` + `.include <bsd.prog.mk>` |
| `_tools/Make-HdaServiceConf.py` | gera `/etc/system.conf.d/hdaudio` (perfil de serviço) |
| `_tools/Make-HdaNonpaeLibs.sh` | recompila `libsys`/`libchardriver`/`libaudiodriver` com a ABI do kernel **e** aplica o `GIROTRON_DMA_FALLBACK` |
| `_tools/Make-HdaProductImage.sh` | monta a imagem de produto com driver + player + som |
| `_tools/tmp-nbmake-i386-nonpae.sh` | atalho de `nbmake` para a árvore de trabalho |
| `_tools/Check-GiroTron-AudioImage.py` | verifica a imagem (ficheiros, inodes, `/dev`) |

Construção (ordem obrigatória, 2026-12-17 — a receita antiga com
`GIROTRON_ABI_INC` e sem apagar o `.o` não funciona, ver §3.11):

```sh
# 1) bibliotecas com a ABI do kernel (non-PAE) + fallback do alloc_contig.
#    APAGAR os objectos antes, senao o nbmake nao recompila e a biblioteca
#    fica PAE (o binario sai igual e o BAR0 volta a nao mapear):
rm -f /root/obj.i386/minix/lib/libsys/*.o \
      /root/obj.i386/minix/lib/libchardriver/*.o \
      /root/obj.i386/minix/lib/libaudiodriver/*.o
sh _tools/Make-HdaNonpaeLibs.sh
# 2) o driver (copia fonte+header+Makefile, apaga hdaudio.o e compila com
#    HDAUDIO_ABI_INC=<arvore do kernel>):
sh _tools/tmp-build-hdaudio.sh
# 3) a imagem entregavel (mantem o rc.local da base):
sh _tools/tmp-make-deliverable.sh
# 4) prova no QEMU com um codec HDA emulado:
python3 _tools/tmp-audio-ram.py _tools/downloads/girotron-15b-llama2-final-menu7-model.img \
    1024 120 -device ich9-intel-hda -device hda-duplex
```

---

## 2. O que o driver faz

1. **PCI**: procura as identidades HDA (Intel/AMD/ATI/NVIDIA/SiS/VIA), reserva o
   dispositivo, liga *bus master*, lê o BAR0 (MMIO) e mapeia-o com
   `sys_umap`/`vm_map_phys`. Escreve no serial cada passo (`hdaudio: ...`) — é a
   única forma de depurar sem ecrã.
2. **Controlador**: espera por `GCTL.CRST`, reinicia os anéis (`CORBRP`/`RIRBRP`),
   lê `CORBSIZE`/`RIRBSIZE` (o valor é o **código** do tamanho, não bytes),
   programa `CORBLBASE`/`RIRBLBASE` e liga `CORBCTL`/`RIRBCTL` com
   `RINTCNT=1` + `CORBCTL.MEIE`.
3. **Codec(s)**: `STATESTS` diz que codecs existem; enumera os *widgets* por
   `Get Parameter` (nós, tipo, capacidades) e encontra o **DAC** (`AUDIO_OUTPUT`)
   e o **PIN** (`AUDIO_OUTPUT`/`PIN_COMPLEX`).
4. **Roteamento**: liga o DAC ao pin (`SET_CONNECT_SEL`/`SET_AMP_GAIN_MUTE`),
   põe o pin em `OUT_ENABLE` e o DAC a 0 dB.
5. **Stream + BDL**: aloca o *buffer* de áudio e o BDL, programa
   `SDxFMT` (taxa/canais/bits, 16 bits), `SDxBDPL`/`SDxBDPU`, `SDxCBL` e corre
   (`SDxCTL.RUN`).
6. **Interrupções**: recebe IRQ, lê `SDxSTS`, reinicia `SDxSTS.BCIS` e chama o
   `handle_int_write()` do `audio_fw` (que revive a tarefa que escreveu o
   fragmento).
7. **Interface MINIX**: o `audio_fw` (libaudiodriver) trata de `open/close/
   read/write/ioctl` e chama o meu `drv_*`: `drv_init`, `drv_init_hw`,
   `drv_reset`, `drv_get_frag_size`, `drv_io_ctl`, `drv_start`, `drv_stop`,
   `drv_pause`, `drv_resume`, `drv_int_sum`, `drv_int` e `drv_get_dma_pos`.
8. **Mixer**: `MIXIOSETVOLUME`/`MIXIOGETVOLUME` aplicam o ganho no DAC e no pin
   (`hda_amp_volume`) — 0..31 na escala do MINIX, convertida para 0..100 %.

---

## 3. Erros encontrados e soluções (na ordem em que apareceram)

### 3.1 `SYS_PRIV_ADD_MEM` OK mas o VM recusa o BAR0

* **Sintoma**: o serviço arrancava, a memória era concedida, mas o MAP falhava
  (`unauthorized mapping`).
* **Causa**: no MINIX 3.3 o `parse_config` procura a configuração do serviço em
  `/etc/system.conf.d/<nome-do-binario>` (o nome vem do **path do binário**) e
  só depois no `/etc/system.conf` global. Um driver colocado em
  `/service/<outro>` herdava o perfil do serviço onde foi colocado.
* **Solução**: `/etc/system.conf.d/hdaudio` com o nome igual ao binário
  (`_tools/Make-HdaServiceConf.py`).

### 3.2 Falha de ABI: kernel non-PAE e cabeçalhos PAE

* **Sintoma**: o kernel copiava o `struct minix_mem_range` errado e
  `mr_limit` ficava 0.
* **Causa**: `phys_bytes` tem 4 bytes no kernel non-PAE e 8 nos cabeçalhos do
  *destdir* (PAE). As estruturas com `phys_bytes` aparecem nas mensagens IPC.
* **Solução**: compilar o driver com os cabeçalhos da árvore do kernel
  (`GIROTRON_ABI_INC=/root/minix-nonpae-fix-ps2/minix/include`).

### 3.3 `libsys`/`libchardriver`/`libaudiodriver` pré-compiladas (PAE)

* **Sintoma**: os *offsets* das mensagens IPC estavam deslocados; o VM recusava
  os mapeamentos.
* **Solução**: `_tools/Make-HdaNonpaeLibs.sh` recompila as três bibliotecas com
  a ABI do kernel.

### 3.4 `micro_delay()` provoca SIGSEGV

* **Sintoma**: o processo do driver morria em `0x178bfbfd`.
* **Causa**: o `tsc_util.c` do `libsys` chama `sys_getcpuinfo()` com um
  `struct cpu_info` de ABI incompatível (o mesmo *fault* que o `ahci` e o
  `at_wini` apanham).
* **Solução**: o driver tem a sua própria espera (`hda_pause()`, *busy loop*
  volátil). **Regra**: não usar `micro_delay()` nesta linha.

### 3.5 Detalhes do controlador que impediam qualquer comando

* Escrever `CORBWP` **por comando** (não uma vez no fim);
* `CORBSIZE`/`RIRBSIZE` devolvem o **código** do tamanho (2^N entradas), não
  bytes — validar antes de usar;
* `RINTCNT=1` + `CORBCTL.MEIE` para não perder respostas;
* ler `STATESTS` **antes** de o limpar (é o que diz que codecs existem);
* o leitor do RIRB salta para `RIRBWP` em vez de contar;
* tempos limite generosos (o codec emulado é lento).

### 3.6 `failed to allocate dma buffer for a channel` — o áudio nunca tocava

* **Sintoma**: `/dev/audio` existia, o serviço estava ativo, mas **nada**
  tocava. No serial: `hdaudio: failed to allocate dma buffer for a channel`.
* **Causa**: o `init_buffers()` da `libaudiodriver` pede memória contígua
  física **abaixo de 16 MB** e alinhada a 64 KB
  (`alloc_contig(size, AC_ALIGN64K|AC_LOWER16M)`). Nesta máquina essa faixa não
  tem um bloco livre desse tamanho e a alocação falha.
* **Solução**: `_tools/Make-HdaNonpaeLibs.sh` aplica o *patch*
  `GIROTRON_DMA_FALLBACK` ao `audio_fw.c`: se a primeira tentativa falhar,
  tenta-se **sem `AC_LOWER16M`** (o áudio não precisa de memória baixa; o DMA
  do MINIX/ia32 endereça 32 bits). A primeira tentativa fica intacta, para não
  mudar o comportamento do `es1370`/`es1371`.

### 3.7 `Sub device 0 is already opened` — a segunda abertura falha

* **Sintoma**: depois de 3.6, a primeira abertura falhava a meio e **todas** as
  seguintes davam `Sub device 0 is already opened` (o sub-dispositivo ficava
  marcado como aberto).
* **Soluções**:
  * o (3.6) resolve a origem;
  * o cliente mantém o canal **aberto entre faixas** (só reabre se o formato
    mudar) com uma pequena retentativa — o fecho anterior pode ainda estar a ser
    processado pelo driver;
  * **um só processo abre `/dev/audio`** (ver `player.md` §3).

### 3.8 `vm BASIC` no perfil de serviço

* **Causa**: `vm BASIC` **restringe** as chamadas de VM; o `alloc_contig` dos
  buffers DMA falha ou fica limitado.
* **Solução**: o perfil **não** declara `vm`. O `es1370` oficial também não
  declara — ver `service es1370` no `/etc/system.conf`.

### 3.9 Escritas com o tamanho errado devolvem `EINVAL`

* **Sintoma**: `write()` falhava com `Fragment size does not match user's buffer
  length`.
* **Causa**: o `audio_fw` só aceita `write()` de exatamente `FragSize` bytes
  (`msg_write()` compara com `sub_dev->FragSize`).
* **Solução** (no cliente): `ioctl(DSPIOMAX)` → `ioctl(DSPIOSIZE)` com o valor
  devolvido → escrever **sempre** esse tamanho, completando com silêncio no
  fim. É o que faz o `playwave` oficial do MINIX e o que o `player` faz.

### 3.10 O *payload* do amplificador sem os bits de canal (som mudo no PC real)

* **Sintoma**: no HP o driver carrega, o `/dev/audio` existe, o player escreve
  sem erro e o `LPIB` avança — **não se ouve nada**. No QEMU o som "funciona".
* **Causa**: o verbo `SET_AMP_GAIN_MUTE` (HDA spec 7.3.4.10) exige os bits
  **13:12** (`LEFT`/`RIGHT`) no *payload*. O driver enviava
  `output|index|mute|gain` sem eles, e um codec Realtek/AMD **descarta** a
  escrita quando nenhum canal está selecionado — os amplificadores ficavam no
  estado de reset (mudo). O codec emulado do QEMU (`intel-hda`/`hda-duplex`,
  `1af4/0022`) não tem amplificadores, por isso o defeito nunca aparecia em
  emulação.
* **Solução**: `HDA_AMP_SET_CHANNELS` (`0x3000`) em todas as escritas de amp;
  `hda_unmute_everything()` percorre todos os widgets do AFG (D0 + *unmute* nos
  amps de entrada e de saída + EAPD dos pins), `hda_setup_output()` alimenta
  **todos** os pins de saída e `hda_reassert_output()` é chamado ao arrancar o
  *stream*. Também se removeu o `SET_CONV_FORMAT` (0x2), que não existe, e o
  formato passou a ir por `SET_STREAM_FORMAT` (0x200).
* **Nota**: `hda_pick_rate()` lê `AC_PAR_PCM` e, se a taxa pedida não for
  suportada, cai para 48 kHz / 44,1 kHz / 32 kHz em vez de ficar em silêncio.

### 3.11 Regressão de construção: as soluções de 3.2/3.3 voltaram a perder-se

* **Sintoma** (2026-12-17): na imagem entregue o `rc.local` dizia
  `GiroTron: HDAudio ativo (/dev/audio)` e **não se ouvia nada**. O estado do
  driver, agora publicado em `/var/run/girotron-hdaudio.status`, dizia:
  `ERRO: BAR0 febd8000 (16384 bytes) nao mapeado: query=0 map=ffffffff/ffffffff`.
* **Causas** (as três ao mesmo tempo):
  1. `_tools/tmp-build-hdaudio.sh` passava `GIROTRON_ABI_INC=…` mas o
     `Makefile` do driver lê **`HDAUDIO_ABI_INC`** → a flag era ignorada e o
     driver voltava a compilar com o `minix/type.h` PAE do sysroot
     (`phys_bytes` de 8 bytes, `struct minix_mem_range` de 16). O próprio driver
     denunciava: `ABI phys_bytes=8 bytes, minix_mem_range=16 bytes`.
  2. O script copiava só `hdaudio.c`/`hdaudio.h` para a árvore de construção: o
     `Makefile` lá era o antigo, **sem** o bloco `.if defined(HDAUDIO_ABI_INC)`.
     (A mesma lição do `tmp-build-eolita.sh`, que já copia o `Makefile`.)
  3. O `-B` do **nbmake** (make da BSD) é **modo de compatibilidade**, não o
     `-B` do GNU make: sem apagar `hdaudio.o` a mudança de flags nunca chegava
     ao compilador (o binário saía com o **mesmo sha** — foi assim que se
     detectou).
  4. E, por baixo, a `libsys` do destdir tinha voltado a ser **PAE**: o
     `vm_map_phys()` dela manda `len` em `phys 12` (e deixa o byte 8 a zero),
     o VM non-PAE lê `len` em `phys 8`, recebe **`len=0`** e responde `EINVAL` —
     `MAP_FAILED` mesmo com o range autorizado. Diagnóstico decisivo: o **mesmo**
     pedido enviado por `_taskcall(VM_PROC_NR, VM_MAP_PHYS, &m)` com os headers
     desta compilação deu `r=0 vaddr=0xefbfb000`.
* **Soluções aplicadas:**
  * `tmp-build-hdaudio.sh`: copia **fonte + `hdaudio.h` + `Makefile`** do
    projeto, apaga `hdaudio.o`/`hdaudio` e compila com
    `HDAUDIO_ABI_INC=/root/minix-nonpae-fix-ps2/minix/include`;
  * o driver passou a montar a mensagem em `hda_map_bar()` (não usa
    `vm_map_phys()` da libsys) e a publicar o veredicto em
    `/var/run/girotron-hdaudio.status`;
  * `Make-HdaNonpaeLibs.sh` reconstruiu `libsys`/`libchardriver`/
    `libaudiodriver` **depois de apagar** `/root/obj.i386/minix/lib/<lib>/*.o`
    (272 compilações) — sem isso o `nbmake` não recompila e a biblioteca fica
    PAE (verificado desmontando `vm_map_phys` na `libsys.a`);
  * `hda_status()` usa `open/write/close` + `vsnprintf` (o driver liga
    `-nodefaultlibs`, não tem `stdio` com `FILE`).
* **Como se verifica em 30 s:** `_tools/tmp-audio-ram.py <img> 1024 120 -device
  ich9-intel-hda -device hda-duplex` → tem de sair `ABI phys_bytes=4 bytes,
  minix_mem_range=8 bytes`, `1.a=… final=…` iguais e `ativo: …`.

---

## 4. Como usar o `/dev/audio` a partir de um programa

1. `fd = open("/dev/audio", O_RDWR);`
2. `ioctl(fd, DSPIOMAX, &frag)` — o driver diz o tamanho máximo de fragmento;
3. `ioctl(fd, DSPIOSIZE, &frag)` — adota-se esse tamanho (tem de dividir o DMA);
4. `ioctl(fd, DSPIOSTEREO, &canais)`, `ioctl(fd, DSPIORATE, &taxa)`,
   `ioctl(fd, DSPIOBITS, &bits)`, `ioctl(fd, DSPIOSIGN, &sign)`;
5. `write(fd, dados, frag_size)` **em ciclo** — cada `write()` bloqueia até a
   DMA consumir o fragmento anterior (é o relógio natural da reprodução);
6. `ioctl(fd, DSPIOPAUSE/RESUME)` e `DSPIORESET` (parar) quando fizer falta;
7. **Fechar o mais depressa possível**: outro processo não consegue abrir
   enquanto o canal estiver aberto.

Volume (partilhado com o desktop): `open("/dev/mixer")` +
`ioctl(fd, MIXIOSETVOLUME, &level)` com `level.device = Dac` e 0..31 em
`left`/`right`; `MIXIOGETVOLUME` para ler.

> O programa de referência é o `/usr/bin/player` (`player.md`); o
> `minix/commands/playwave` oficial também toca WAV e serve de comparação.

---

## 5. Diagnóstico

* O driver escreve cada passo no **console serial** (`hdaudio: ...`). No QEMU o
  serial vai para ficheiro com `-serial file:...`; com `cttyline=1` nos
  argumentos de arranque o `printf` do kernel também sai por lá.
* **O veredicto do driver (2026-12-17) fica em
  `/var/run/girotron-hdaudio.status`** — `hda_status()` escreve lá uma linha:
  `ativo: <pci> codec <id> dac nid N pin nid M stream S tag T (GCAP=… SDO=…)`,
  `PARCIAL: …` (codec com DAC/pin mas o caminho de saída falhou — EAPD/routing)
  ou `ERRO: …` (sem controlador, sem codec, BAR não mapeado, sem BDL, com os
  valores do passo que falhou). No desktop: Gerenciador de Status → linha
  **`SOM DRV:`**; na sonda (F11 no Eolita) → linha **`hdaudio`** em
  `SERVICOS (leitura ao vivo)`. O ficheiro do desktop sobre `/dev/audio` é
  `/var/run/girotron-som.status` (linha **`SOM:`** no painel, linha `som` na
  sonda).
* Sem teclado nem VNC, o harnes `_tools/tmp-audio-ram.py` arranca a imagem com
  QMP, espera o desktop, faz `screendump` e despeja a RAM do guest em fatias
  (`pmemsave`), mostrando as linhas `hdaudio: …` do **log** (o `printf` dos
  serviços não vai para o tty00) e o conteúdo do `.status`.
* Mensagens que interessam: `codec 0 (...) DAC nid 2, pin nid 3 -- /dev/audio
  pronto`, `failed to allocate dma buffer` (3.6), `Sub device 0 is already
  opened` (3.7).
* O `rc.local` publica `GiroTron: HDAudio ativo (/dev/audio)` e a lista de nós
  em `/dev` (`audio`, `mixer`) — **atenção**: essa linha só prova que o
  `service up` devolveu 0; a prova de som é o `SOM DRV`.
* O `player` publica o seu estado em `/var/run/girotron-player.state` e o log em
  `/var/run/girotron-player.log` (ambos aparecem na janela do Player).

## 6. Limitações conhecidas

* Sem validação no hardware real (BIOS/FCH AMD/Radeon R7 não são emulados pelo
  QEMU). Compatibilidade preparada para Intel e AMD (`pci device` no perfil).
* Sem suporte a múltiplos streams nem a gravidade (`/dev/audio` é só
  reprodução, com `HDAC_PLAY`).
* Um só utilizador de `/dev/audio` de cada vez (limite do `audio_fw`).
* 16 bits por amostra, mono ou estéreo; taxas 8000..192000 Hz.

---

## 7. Teste no HP EliteDesk 705 G1 — procedimento e critérios (2026-12-17)

**Decisão do operador (2026-12-17):** levar **esta** imagem e testar no HP com o
áudio a arrancar **no boot** (como o `rc.local` da base faz), apesar da regra
«som só depois de montar as partições» — até agora o driver morria no BAR0 e não
fazia I/O; agora inicializa o hardware a sério nessa janela. **Se as unidades do
HD desaparecerem do Eolita, muda-se para áudio a pedido** (o desktop sobe o
`/service/hdaudio` depois de as partições montarem; o `rc.local` continua
intocado).

Imagem a gravar:

```
_tools/downloads/girotron-15b-llama2-final-menu7-model.img
sha256 d4cac9ee9500ac5d66182083dc1c633e57e586b2b9d46124d9a2801689f19848
girotron   b9ca4112…  (733 796 B)      hdaudio  251fd622…  (78 738 B)
```

Passos (menu 1 = entrada por omissão):

1. **Arranque:** esperar a interface (`BEM-VINDO AO GIROTRON`).
2. **Unidades do HD (o teste crítico desta ronda):** abrir o Eolita e confirmar
   que as partições do disco aparecem em `Unidades` (`HD c0d0pN`) e que uma
   delas abre. Se **desaparecerem**, parar aqui — é o cenário de regressão.
3. **Estado do som:** abrir o **Gerenciador de Status** e ler as duas linhas:
   `SOM:` (veredicto do desktop sobre `/dev/audio`) e **`SOM DRV:`** (veredicto
   do driver). Interessa o prefixo: `ativo:` / `PARCIAL:` / `ERRO:`.
4. **Som audível:** o som de abertura (`/desktop/sons/girotron-startup.wav`) e o
   Player. O ícone de volume no topo mostra o nível e o mudo.
5. **Recolha para diagnóstico (se der):** abrir um volume FAT no Eolita e premir
   **F11** — grava `sonda.md` nesse volume com as secções todas, incluindo as
   linhas `hdaudio` e `som` de `SERVICOS (leitura ao vivo)` e o registo de
   arranque. Trazer esse ficheiro.

Critérios de decisão:

| resultado | leitura | passo seguinte |
|---|---|---|
| HD intacto + `SOM DRV: ativo:` + som audível | tudo certo | fechar o assunto do som |
| HD intacto + `SOM DRV: PARCIAL: …` | codec tem DAC/pin, o caminho de saída falhou (típico Realtek: EAPD/routing) | afinar `hda_setup_output()`/`hda_reassert_output()` para o codec Realtek (ver 3.10) |
| HD intacto + `SOM DRV: ERRO: …` | falhou antes do stream; o texto diz o passo (sem controlador/codec/BAR/BDL) | corrigir o passo indicado |
| HD **perdido** | a regra «som só depois de montar as partições» estava certa | mudar para áudio **a pedido** (sem tocar no `rc.local`) e repetir o teste |

Em QEMU (perfil do alvo, sem controlador HDA na emulação) o esperado é
`SOM DRV: ERRO: nenhum controlador HDA no PCI (nem id conhecido, nem classe
04/03)` — não é falha: o `q35` daquele QEMU não traz HDA; com
`-device ich9-intel-hda -device hda-duplex` dá `ativo: …` (§3.11).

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