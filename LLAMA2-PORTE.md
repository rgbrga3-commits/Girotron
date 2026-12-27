# Porte do llama2 para o GiroTron — `girotron-15b-llama2.img`

Data: 2026-12-13. Linha: **15b semPAE** (nunca misturar com PAE/AVX v69).

## Imagem entregável (nome distinto)

```
_tools/downloads/girotron-15b-llama2.img
sha256 cbbae7655e41a7df86fb9565f2ffcaecaa7b5a3a605b5c2354f3182df9b9f7d3
295 698 432 bytes (282 MiB)
```

Base não alterada: `_tools/downloads/girotron-15b-eolita-noscan.img`
(sha256 `02c13e9d534c9f014def7b37897a213718382892b8c3294f87f1a63b6b7c017c`).
Binário embutido: `/usr/bin/girotron_llm` (modo `0755`, 275 841 B,
sha256 `96767becf85120a09232d4dc45e8a886f0e1fce81de00d41eb023d649bba9162`).
Lê o modelo diretamente de uma partição FAT (lib `girotron_fat`) e reúne
servidor, cliente (endpoint) e gestor de ficheiros — tudo **desmembrado** do
`desktop.c`.

## Resalvas ao desktop (desmembramento estilo KolibriOS)

* O `girotron_desktop.c` **não foi alterado**: a inferência não vive no desktop.
* O llama2 é um **utilitário binário independente** (`/usr/bin/girotron_llm`),
  lançado como qualquer outro programa; o desktop continua a lançar binários.
* Mantidos intactos: Eolita (`/usr/bin/girotron`), `/service/ahci`,
  `/etc/devmand/scripts/block`, `/usr/etc/rc.local`, `player` e áudio.

## Camadas da transformação (pasta `minix/commands/girotron_llm/`)

| Camada | Ficheiro | Papel |
|---|---|---|
| Atenção | `girotron_attention.h` | `girotron_attention_forward()` substitui a multihead attention; `entropy_mask` por `gravity` (1.0 = idêntico ao original). |
| Serviço/utilizador | `girotron_llm_main.c` | Inclui `run.c` (`-DGIROTRON_LLM_SERVICE`), define `girotron_gravity` e os comandos `serve`/`ask`/`status`. |
| Modelo | `run.c` (llama2.c) | Inclui `girotron_attention.h` e chama a camada de atenção no `forward()`; `main` fica `llm_main_unused`. |
| Protocolo | `girotron_llm.h` | Pedido/resposta IPC, `girotron_llm_query()`, conversão gravity↔u16. |
| Amostrador | `girotron_llm_sampler.h` | `temperature`/`top-p` por gravity e desrupção por entropia. |
| Contexto | `girotron_llm_hdc_context.h` | Três níveis HDC (working/episodic/semantic). |
| Cliente | `girotron_llm_client.c` | FIFO `/var/run/girotron-llm-req` / `resp`. |
| Referência | `girotron_llm_service.c` | Versão original do serviço; conservada sem entrar no build. |

`girotron_llm_service.c` assumia tipos exportados (`Config_llama2`,
`transformer_config`) que o `run.c` upstream não tem; por isso o build usa um
único translation unit (`girotron_llm_main.c` inclui `run.c`), mantendo o
`run.c` válido standalone quando `GIROTRON_LLM_SERVICE` não está definido.

## Build

```
sh _tools/tmp-llama2-setup.sh     # copia camadas + baixa run.c (karpathy)
sh _tools/tmp-build-llama2.sh     # nbmake-i386 -> destdir.i386/usr/bin/girotron_llm
sh _tools/Make-Llama2Image.sh     # injeta no ramroot -> girotron-15b-llama2.img
```

Toolchain: `/root/obj.i386/tooldir.*/bin/i586-elf32-minix-gcc` + `nbmake-i386`
(`ARCH=i386 OBJ=/root/obj.i386 CROSS_TOOLS=... DESTDIR=/root/obj.i386/destdir.i386`).

## Teste no QEMU do WSL (perfil HP EliteDesk 705 G1)

```
sh _tools/Run-GiroTron-Llama2-QEMU.sh [imagem] [segundos]
```

Perfil: `-machine q35`, `-vga none -device ati-vga`, `-cpu Opteron_G5`,
`-smp 4`, `-m 1024M`, `-device pci-ohci`, `-accel tcg` (o QEMU do Windows não
serve por causa do AVX). `-snapshot=on`, serial em `/tmp/llama2-serial.log`,
screendump em `/tmp/llama2-screen.ppm` (convertido com `_tools/ppm2png.py`).

Evidências:

* Interface: `_tools/test-results/llama2-final.png` — desktop GiroTron com
  “BEM-VINDO AO GIROTRON”, dock G/E/M/P/T e `VBE 1024x768`.
* Execução do utilitário (imagem de teste `girotron-15b-llama2-exectest.img`):
  o serial mostra `EXECTEST: inicio`, `-rwxr-xr-x ... /usr/bin/girotron_llm`,
  `girotron_llm: ok`, `EXECTEST: rc=0`.

## Correção obrigatória em `Patch-GiroTron-RamRootFile.py`

O `--add` marcava o bit do imap em `ino-1`; o MFS usa **bit = número do inode**
(`minix/fs/mfs/inode.c`: `inumb = (int) b`; `super.c`: `map_bits = s_ninodes+1`).
Resultado antes da correção: inode novo “livre” para o MINIX → `EACCES`
(`permission denied`, rc=126). Corrigido `InodeAllocator.allocate()` para
`bit = ino` (só afeta o `--add`). O `ZoneAllocator` já estava certo
(`b = z - (firstdatazone - 1)`, `cache.c`).

## Limitações e próximos passos

* Não há modelo/tokenizer embutidos (ex.: TinyStories 15M + `tokenizer.bin`);
  sem eles o serviço não gera texto. `girotron_llm serve <modelo> <tokenizer>`
  fica pronto para quando os ficheiros estiverem acessíveis no guest.
* A imagem de teste `girotron-15b-llama2-exectest.img` substitui o `rc.local`
  apenas para provar a execução; **não é entregável**.
* Próximas fases: ligar `serve`/`daemon` ao arranque (fora do desktop), gravity
  na janela Chat e HDC nos três níveis.

## Aplicações binárias (desmembramento tipo KolibriOS)

`girotron_desktop.c` continua **intocado**. As funcionalidades vivem como
utilitários autónomos no binário `/usr/bin/girotron_llm`:

| Comando | Papel |
|---|---|
| `serve <modelo> <tokenizer>` | servidor (foreground) |
| `serve-fat [dev]` | servidor lendo o modelo de uma partição FAT |
| `daemon [dev]` | servidor em **segundo plano** (fork+setsid); publica `/var/run/girotron-llm.endpoint` |
| `ask <g> <prompt>` | cliente do servidor (IPC por FIFO) |
| `ask-fat <g> <n> <prompt> [dev]` | cliente + grava `RESPOSTA.TXT` na FAT |
| `load [dev]` | carrega o modelo do HD (FAT) para `/tmp/girotron-llm` (HD → llama2) |
| `ls <pasta-minix\|dev-fat>` | **gestor de ficheiros/diretórios** (MINIX por `opendir`, FAT por `girotron_fat`) |
| `status` | sonda de vida |

## Disco com os ficheiros reais (FAT32)

```
_tools/downloads/girotron-llm-model-disk.img   100 MB, MBR + FAT32 LBA (tipo 0x0C)
sha256 81a5056af21d2ca2cb96c82abdeaa314fcb5abcafb3c49a7fd9aa824c4076adb
  stories15M.bin  60 816 028 B  sha256 cd590644...   (config 288/768/6/6/6/32000/256)
  tokenizer.bin      433 869 B  sha256 50a52ef8...
```
Criado por `_tools/Make-GiroTron-Llama2-Disk.sh` (mkfs.vfat + mcopy + parted),
no molde dos testes de partição FAT.

## Validação no HOST (WSL) — pipeline completo

`_tools/Test-Llama2-Apps.sh` compila o mesmo código para Linux e exercita
`ls`, `load`, `daemon`, `ask-fat`. Saída real:

```
== gestor de ficheiros: ls (FAT) ==
  60816028  stories15M.bin
    433869  tokenizer.bin
== carregar modelo do HD (FAT) para o llama2 ==
modelo carregado de <partição> para /tmp/girotron-llm
== servidor em segundo plano (daemon + endpoint) ==
endpoint pronto apos 8s
== cliente do llama2 (ask-fat) ==
, there was a little girl named Lily. She loved to play outside in the sun. ...
== RESPOSTA.TXT na FAT ==   (o mesmo texto, gravado no próprio disco)
```

## Limitação em aberto (guest MINIX a ler o 2.º disco)

No QEMU do WSL, com o disco de dados em `-drive ...,if=ide,index=1`, o guest
cria `/dev/c0d1p0..p3` mas `open` devolve `ENXIO (6)` — o `ahci` só reclamou
`/dev/c0d0` (`ahci dono do /dev/c0d0`). Com o molde do runner do projeto
(`-device ich9-ahci` + `ide-hd,bus=ahci.0`) esta imagem RAM-root deixa de
arrancar (serial vazio). A **leitura FAT + inferência estão provadas no host**;
falta apenas fechar o anexo do 2.º disco no arranque (ou usar o molde USB do
projeto, `/dev/usb_diskN`). A imagem entregável arranca normalmente sem o disco
de dados (desktop gráfico confirmado).

## Estado do desmembramento do desktop

- `minix/commands/girotron/girotron_desktop.c`: **sem alterações** (estado de arte).
- Cada função nova entra como binário independente (`girotron_llm`), a lançar do
  console/dock; é o caminho para um desktop.

## Alterações ao Eolita/desktop (2026-12-13, pedido do utilizador)

- **Sonda:** `SONDA_CLIPBOARD_NAME` passou de `"sonda.txt"` para `"sonda.md"` (e
  o alternativo `sonda-%d.txt` → `sonda-%d.md`).
- **Sonda (captura cosmética):** a captura em memória do relatório fica limitada
  aos **primeiros 255 caracteres** (o ficheiro/clipboard mantém o relatório
  **completo**). Alteração em `sonda_publish_report()`.
- **Regra nova do projeto** (`.clinerules`): quando a letra escolhida para um
  programa já estiver ocupada no dock, o `app_catalog` insere-o no **sub-menu**
  dessa letra (não cria uma segunda letra). Molde existente: a letra `P`.
- Eolita recompilado: `/usr/bin/girotron` = `ea6c41541e9b5553753887dd9e53b0645212f48d1299f7ec9091a5f5d80016ea`
  (678 032 B).

## Player independente (desmembrado)

Novo módulo `minix/commands/girotron_player/` → `/usr/bin/girotron_player`
(`a7186f9434b1bd757dadec1321a190c4e6b8cb1a4aede35dc5d6790c6f7fc3c2`, 204 074 B),
que **lê a linha de comando**:

```
girotron_player                  lista /desktop/sons
girotron_player <pasta>          lista os *.wav e *.mp3 da pasta
girotron_player <ficheiro.wav>   toca o WAV em /dev/audio
girotron_player <ficheiro.mp3>   reconhece/lista o MP3 (falta descodificador)
```

Não substitui o `/usr/bin/player` residente do áudio (estado de arte): é um
utilitário à parte, no espírito de um binário por função.

## APP_LLM — layout (v2) e modelo

- **Coluna esquerda (~30%)**: contentor **UNIDADES** em cima (RAM-disk `/` +
  partições HD, incluindo `/dev/c0d0p2` FAT32 que a sonda confirma) e, por
  baixo, o contentor **FICHEIROS** (pastas/ficheiros; `.bin` = modelo).
- **Coluna direita (~70%)**: **CHAT** com área de texto de auto-rolagem (mostra
  o fim da resposta), linha de **prompt** e **botão ENVIAR**.
- Navegação: **TAB** alterna UNIDADES → FICHEIROS → CHAT; **setas cima/baixo**
  movem o item da lista em foco; **ENTER** escolhe/envia; clique também funciona
  (botão ENVIAR e listas).
- Modelo: **`stories15M.bin` por omissão**; escolher outro `.bin` reconfigura o
  alvo. O **tokenizer é sempre o embutido** (`/usr/bin/tokenizer.bin`).
- Listagens/consulta correm **num filho** (`girotron_llm ls` / `ask-file`), o
  ciclo principal só lê ficheiros (nunca bloqueia).
- Ao abrir a janela, o **serviço arranca em segundo plano** (`girotron_llm daemon
  /dev/c0d0p2 <modelo>`): usa `stories15M.bin` (que o utilizador pôs na FAT
  `/dev/c0d0p2`) e o tokenizer **embutido**. O `ask-file` espera até 180 s pelo
  endpoint (o modelo de 58 MB demora a carregar) — sempre no filho.
- A **barra branca de status acima do dock** (`PCI:… | AT_WINI:… | HDC:… |
  DISCO:…`) foi **ocultada**: em `draw_desktop()` deixou de se desenhar o fundo
  branco e as duas linhas de estado. O balão MSG (`draw_msg_bubble`) também
  ficou inativo. A `sonda.md` substitui ambos.
- Eolita: `5f3d34a85a6417eb7d89b546c06c1c5575a10101584b9c9896d026c0c7ec07fb`.

## APP_LLM v4 — fecho, bordas, histórico e RAG HDC

- **ESC fecha** a janela do Utilitário IA.
- **Borda verde-amarela** (`rgb(154,205,50)`) à volta da caixa de prompt e
  **borda azul** à volta do campo de resposta.
- **Histórico da conversa** (`llm_log`): o prompt e a resposta ficam visíveis e
  o texto **auto-rola para o fim** (mostram-se sempre os últimos ~560 chars).
- O envio leva a **cauda do histórico** como contexto normal do chat (o serviço
  junta depois o RAG).
- **RAG HDC local** no serviço (`girotron_llm`): carrega
  `/var/run/girotron-boot.log`, a sonda (`/var/run/girotron-clipboard.txt`) e o
  texto da página inicial; cada registo vira um **hipervetor de 1024 bits**;
  antes de gerar, faz **busca vetorial por similaridade** (Hamming) e injeta o
  melhor registo no prompt (`[HDC: …]`). Limiar ~55%.
- **Amostragem**: `-t 1.00` e `-p 0.9` fixos (recomendação oficial do modelo);
  variar um de cada vez se necessário. O `gravity` fica só informativo.
- **Modelos no HD `X:` (`/dev/c0d0p2`)**: `stories15M.bin` (60 816 028 B,
  `cd590644…`) e `TinyChat15M.bin` (60 816 028 B, `3dd8747418af572c23ea3e2765b5cf2d5a8b1e0ba24d08cdff143b948ff51d5d`).
  Ambos são listados no contentor FICHEIROS da APP_LLM (letra A).
- **Input (teclado/rato) — correção**: o serviço **já não arranca ao abrir** a
  janela (ler 58 MB da FAT saturava o VFS, que no MINIX é servidor único, e
  prendia o leitor `kbdmux`/`mousemux`). Só arranca no **1.º ENVIO**. Além
  disso, a cópia do modelo faz `nanosleep` de 20 ms por bloco (cede o VFS).
- **APP_LLM v5**: navegação em pastas no contentor FICHEIROS (entra na pasta,
  `..` no topo para voltar) e **texto com quebra automática** (chat e prompt
  respeitam as bordas; `llm_draw_wrapped`).
- **Reinício**: `desktop_reboot()` tenta primeiro a via **direta** `reboot(2)`
  (com a interface viva o PM reinicia logo) e só depois o script da RAM. Isto
  corrige o modal (CTRL+ALT+DEL) e o botão do computador (ícone da barra).
- Binários: Eolita `3f2fc3bcdd8173165c310cfb9f1551752d4047bca547bbd33668da604e43e531`,
  `girotron_llm` `07625c549c67f8eea9fa7ef38218485b985a14441940f680b46622e2d04f1a8e`.

## Implementado — opção 7 "Pular boot" no menu (INT 0x18)

Feito na fonte do **monitor de boot** (`sys/arch/i386/stand`), tanto na árvore
MINIX como na cópia do projeto (é a cópia do projeto que o builder usa):

- **`lib/biosnextboot.S`** (novo): `ENTRY(nextboot)` faz `prot_to_real` →
  `int $0x18` → `real_to_prot` (mesmo molde do `biosreboot.S`, que faz `0x19`).
  Acrescentado a `SRCS` em `lib/Makefile`.
- **`boot/boot2.c`**: novo comando `nextboot` na tabela de comandos +
  `command_nextboot()` que imprime e chama `nextboot()`.
- **`_tools/boot/BOOT.CFG`**: menu **renumerado 1..7** (estava 1,3,4,5,6,2) e
  acrescentada `menu=7 - Pular boot (INT 0x18 -> proximo dispositivo):nextboot`.
- **`Build-GiroTron-RAMRoot-Image.sh`**: o loop de cópia passou a copiar
  `vbe.c pcio.c biosnextboot.S Makefile` para a árvore MINIX.

Reconstrução verificada (toolchain MINIX):
```
boot_monitor  98 076 B  sha256 76eb28610874ec170d98a3a27091844149074f9fddf00d588f0f1ba312c8ba8f
  + command_nextboot   (boot2.o)
  + nextboot           .text 0x1dc8  (biosnextboot.o)
```

Para **injectar na imagem entregável** é preciso correr o builder completo
(`sh Build-GiroTron-15b-Final-Image.sh`, que corre o
`Build-GiroTron-RAMRoot-Image.sh`): ele estagia o `boot_monitor` em
`/usr/mdec/boot_monitor` e volta a montar a imagem com o `BOOT.CFG` novo.
(É um build longo; o `boot_monitor` já foi validado aqui.)
- Binários: Eolita `e913cf2f0c57f9e4a624cc43f1a6708d9a8017661ab2c81c8430b5f5f62f8625`,
  `girotron_llm` `6004a8ac8dd67e70862b0001d30a9a4e4f378be6f3f535141aac0e999fc3be13`.

## Sonda e resoluções

Ver `SONDA-ANALISE.md` (criado a 2026-12-13): confirma que o HD monta
(`/dev/c0d0p2` FAT32), explica que o modelo **não cabe embutido** no
`MOD06_MEMORY` (≈58 MB; só o tokenizer de 0,43 MB coube) e propõe pôr o modelo
na FAT do HD (ou USB) como padrão.---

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