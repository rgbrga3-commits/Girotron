# Sonda do console (o diagnostico do arranque USB/HDC)

A sonda e um comando embutido do console GiroTron (janela TERM): escreve-se
`sonda` na linha de comando e ela faz um retrato do arranque. **Nao faz IPC nem
espera por nada**: abre ficheiros, dispositivos e o registo do rc, e por isso
nao pode encravar o HDC (licao da sonda IPC antiga).

- Relatorio completo: `/var/run/girotron-clipboard.txt` (em RAM, sobrevive a
  fechar a janela). No Eolita, **F11** escreve-o como ficheiro `sonda.txt`.
- Resumo em memoria: reaparece no console mesmo depois de LIMPAR.

## Seccoes, pela ordem do relatorio

| Seccao | Responde a |
|---|---|
| cabecalho | hora da amostra, barra de estado, `desktop.ready` (por existencia) e `usb.request` (FIFO, so stat) |
| `TEMPOS` | **idade (mtime) de cada ficheiro do arranque** + 1a linha do `girotron-boot.log` (= hora do arranque) |
| `SERVICOS (leitura ao vivo)` | os 7 `.status`: pci, at_wini, hdc-boot, hdc, usb, input, pckbd |
| `MARCADORES DE VARIANTE` | `/etc/girotron-rawprobe-test`, `-usb-io-test`, `-bootlog` (mudam o ramo do rc) |
| `PROCESSOS` | pid do devmand (com `kill -0`: VIVO/MORTO) e marcador do usbd |
| `TERMINAL` | escrita com `O_NONBLOCK` em `/dev/tty00` e `/dev/console`: `CAIXA CHEIA` = **e ali que o `boot_status` do rc se prendia** |
| `NOS DE /dev` | todos os nos (`usb_disk*`, `c0d*`, `kbdmux`, `mousemux`, `pckbd`, `log`) e quantos entram na lista de probes |
| `MONTAGEM` | `open()` + FAT/NTFS de **todos** os nos de bloco presentes (nao so o primeiro) |
| `ESCRITA` | **so' com `sonda` + `escrita` nos parametros**: `O_RDWR` + `DIOCFLUSH` + `gntfs_mount_rw` (a prova que nao altera um byte). Sem o parametro a seccao diz `nao executada` |
| `RESIDUOS DE TIMEOUT` | `girotron-timeout-<pid>.expired` com bytes = **houve timeout**; o boot.log diz qual |
| `VEREDICTO` | cruza a cadeia do arranque com a prova fisica e para na primeira etapa que falhou |
| `RASTOS` | `girotron-boot.log` (cronologia), `pci-init.log`, `devmand-debug.log`, `girotron-hdc.log`, `rc-errors.log` |
| `REGISTOS DO PAINEL DISK` | a mesma copia que o painel DISK mostra (~1 s mais antiga que a leitura ao vivo) |
| `SEGUNDA AMOSTRA` | +12 s: estados, tempos, processos, timeouts e o **fim** do boot.log (a transicao, nao a fotografia) |

## 2026-12-17 — a sonda do console deixou de "disparar" o HD e a interface

Relato do operador (HP EliteDesk 705 G1): *"a sonda ativada pelo console está
com o mesmo sintoma (ativa a lentidão na interface) e não termina a tarefa e o HD
parece estar disparando em processos de leitura ou gravação ao ativar a sonda"*.

Causa, no codigo:

1. **`sonda_write_probe()`** abria cada no de bloco em `O_RDWR`, mandava
   `DIOCFLUSH` (flush do cache do disco) e fazia `gntfs_mount_rw` + contagem de
   clusters livres — um teste de **escrita** no disco real, todos os que a sonda
   corresse.
2. **A contagem de LIVRES/USADOS lia o $Bitmap/FAT inteiro**: em pedidos de
   4 KB, ate' 4 MB (NTFS com 128 GB) ou o FAT todo (FAT32 sem contagem no
   FSInfo = `gfat_volume_info()` percorre o FAT cluster a cluster). O **VFS serve
   um pedido de cada vez**: cada `read()` desses segurava tambem os ficheiros de
   `/var/run` que o ciclo do desktop le, e o ecra ficava a espera.
3. Sem prazo: se um volume respondesse devagar, o filho ficava pendurado (e o
   `console_probe` recusava novas sondas com "ja' a correr").

O que passou a ser:

* **so' leitura por omissao** — `sonda` (comando ou botao SONDA) nao abre nada
  em `O_RDWR`. A prova de escrita liga-se a pedido:
  `sonda` na linha de comando + `escrita` na linha dos parametros;
* `SONDA_COUNT_LIMIT_CLUSTERS` (1M clusters = 4 GB em 4 KB): acima disto a
  contagem de livres/usados nao e' pedida — a linha do volume diz
  `livres=?`/`usados=?` com o motivo ($Bitmap/FAT nao varrido); em FAT so' se
  usa o FSInfo, nunca a varredura do FAT;
* `SONDA_CHILD_MAX_SECONDS` (80 s): o filho leva `alarm()`; ao prazo o pai
  publica o que ja' esta' no relatorio, com a nota
  `== sonda interrompida pelo prazo de 80 s (sinal N): relatorio PARCIAL ==` e
  o `result` do console em "Sonda PARCIAL (...)";
* o filho ja' nao escreve no `console_text` (e' a copia do pai depois do
  `fork()`): o resumo no console continua a ser posto por
  `sonda_publish_report()`, no pai.

## O que mudou nesta versao (e porque)

O primeiro diagnostico em hardware (2026-11-23) falhou por tres motivos, todos
corrigidos aqui:

1. **Ficheiros com `errno` lido como estado.** O dump dizia
   `ARQUIVO: /var/run/girotron-hdc.status -> indisponivel (errno 2)` e isso foi
   lido como um estado do servico; era so um ficheiro que o arranque nunca criou.
   Agora diz `inexistente, o arranque nunca o criou` e `existe mas esta vazio`.
2. **Um no sem driver lido como disco.** A sonda abria apenas o **primeiro** no
   de bloco de cada tipo, e `/dev/c0d0p0` existe sempre (no do MAKEDEV, mesmo sem
   driver): `errno 6 = ENXIO` foi traduzido como "o disco esta somente leitura
   para o driver". Agora sonde todos os nos presentes e o ENXIO e traduzido:
   "sem driver/servico neste no".
3. **Fotografia sem idades.** O arranque foi lido a meio (`pci: iniciando`) e nao
   havia forma de distinguir "ainda a caminho" de "morreu ha minutos". Agora ha
   `TEMPOS` (mtime + idade) e a `SEGUNDA AMOSTRA`, escrita pelo **ciclo
   principal** 12 s depois (nada de `sleep` dentro do comando, que congelaria a
   interface; e nada de `open()` em dispositivo nessa segunda passagem, que num
   disco USB lento leva dezenas de segundos).

Outras correcoes: o relatorio passou de 8 KB para 32 KB (o boot.log do rc tem
varios KB); `desktop.ready` e lido por existencia (e um marcador de 0 bytes,
ler o conteudo dizia "ausente"); `/var/run/girotron-usb.request` **nunca e
aberto** (e um FIFO: `open(O_RDONLY)` bloqueava a interface).

## 2026-11-24: o que a sonda no hardware provou (e o que foi corrigido)

A primeira sonda real (24-11-2026 12:07) mostrou que o arranque **parava a
escrever no ecra/serie** -- nao era o PCI nem o usbd:

* o `boot.log` termina em `scanning USB disks for HDC partition` e **nao tem**
  `GiroTron: iniciando PCI: ativo`, apesar de `pci.status` = `ativo` (12:07:11);
* `/var/run/girotron-pci.lock` ainda existe: o `start_pci_service` nunca chegou
  ao `rmdir` (rc:329);
* `girotron-usbd.started` ausente, `devmand-debug.log` **vazio** e nenhum
  `/dev/usb_disk*`;
* **todos** os `girotron-timeout-*.expired` com 0 bytes e os `.cancel` com 7:
  nenhum `run_with_timeout` disparou -- o processo ficou *bloqueado*, nao morreu;
* `pci, at_wini, ahci` = `ativo` e o disco interno a funcionar (NTFS 348 GB,
  FAT32 `FATX`, NTFS `hd livre`): o armazenamento nao dependia do pendrive.

Causa: o `boot_status` escrevia em `/dev/console` (porque o `girotron_vbe` chega
vazio ao rc -- veja-se `GiroTron: VBE handoff=` no proprio log) **antes** de
gravar o registo em ficheiro. Com o VBE ativo ninguem le esse no, o buffer
enche-se e o worker do rc fica preso para sempre. O `/dev/tty00` nao era o
culpado: o desktop escreve nele (`exec girotron --desktop >/dev/tty00`) e
funcionou durante a sonda.

Correcoes aplicadas (`minix/releasetools/girotron_x86.rc` +
`minix/commands/girotron/girotron_desktop.c`):

1. `boot_status` grava **primeiro** em `/var/run/girotron-boot.log`; o eco passa
   por `terminal_echo` (segundo plano, tecto de 400 linhas, desligavel);
2. `probe_terminal` decide **uma vez**, com prazo de 3 s, se o terminal aceita
   escrita; se bloquear, `girotron_terminal_ok=no` e o diagnostico fica so no
   ficheiro (`terminal_dump`/`terminal_copy`/`terminal_ps` pelo mesmo caminho);
3. **P1**: o worker do HDC deixou de escrever em `pci.status` (so o worker do PCI
   o faz, e o texto `aguardando USB host` desapareceu);
4. **P4**: falhar o PCI/`tempo esgotado` ja nao faz `exit 0` -- o `at_wini`/`ahci`
   continuam a ser tentados, para haver sempre disco interno;
5. **P7**: o rasto do PCI (`init_complete=`) fica no `boot.log`, porque o `exit 0`
   do `service up` nao prova que o servidor PCI chegou ao fim;
6. **rato (nao opcional)**: o desktop exige `/dev/mousemux` (sem ele devolve -1 e
   volta a tentar 300x, registando o motivo em `girotron-boot.log`); o rc regista
   `girotron_input_report` e os nos `/dev/usb_mouse*`. O `mousemux` e alimentado
   pelo `pckbd` (rato PS/2, incluindo a emulacao que o BIOS faz do rato USB) e
   pelo `usb_hid` (rato USB nativo, emulado para o servidor `input`).
7. a sonda ganhou a seccao `TERMINAL`, que prova numericamente quem esta cheio
   (`CAIXA CHEIA ... EAGAIN`).

Se o proximo `sonda.txt` mostrar `TERMINAL /dev/console: CAIXA CHEIA`, esta
confirmado; se o `boot.log` chegar a `usbd ativo` e a `HDC using USB storage`,
a cadeia USB fechou.

## Rato que nao funciona (o que o sonda.txt de 24-11-2026 19:13 mostrou)

O arranque ja chegou ao fim (`usbd` vivo, `input=ativo (kbdmux+mousemux)`,
`GiroTron Desktop: entrada completa`), mas:

* `Rato: /dev/mousemux aberto pelo desktop; eventos=0 destes USB HID=0 PS/2=0`
  -- o desktop tem o no aberto e **nao ha um unico evento**: nao e o desktop;
* `/dev/pckbd` AUSENTE e nenhum `/dev/usb_disk*`: nao ha nem rato PS/2 nem
  rato USB enumerado;
* `devmand-debug.log` vazio e o usbd a terminar em
  `USBD-TRACE: xHCI root-port scan active` sem uma linha de porta;
* `USBD: xHCI: Intel port routing not applicable (vendor 0x1022)`: num AMD o
  driver nao entrega as portas USB 2.0 ao xHCI. Se o chipset as deixou no
  **EHCI companion**, o xHCI inicializa mas nunca ve um dispositivo, e o
  `auto` ficava ali (era o primeiro da lista).

Correcoes desta versao:

1. `usbd_i386.c`: o `auto` passa a tentar **EHCI, UHCI, OHCI e so depois xHCI**;
   um rato/pendrive USB 2.0 aparece sem depender do port routing do chipset. O
   xHCI continua a ser usado em maquinas que so o tenham e pode ser forcado
   (`girotron_usb_controller=xhci`).
2. `xhci.c`: no arranque, o log passa a ter o estado de **todas** as portas
   (`xHCI: port N PORTSC=... pp= ccs= speed=`). Todas com `ccs=0` = as portas
   nao estao no xHCI (mensagem final sugere `girotron_usb_controller=ehci`).
3. `rc`: o controlador pedido fica no `boot.log`
   (`USB experimental selecionado no boot (girotron_usb_controller=...)`) e o
   `terminal_ps` deixou de chamar o `ps` (o `rc-errors.log` dizia
   `/bin/ps: not found` -- a imagem nao instala o `ps`).

O que fazer no PC, por ordem:

1. Arrancar com a entrada de menu **"USB forcado EHCI"** (`menu=5`). Se o rato e
   o pendrive aparecerem, o chipset tinha as portas USB 2.0 no EHCI e a
   correcao do `auto` resolve-o sem mais nada.
2. Se o EHCI nao existir, testar **"USB forcado xHCI"** (`menu=6`) e ler no
   `sonda.txt` as linhas `xHCI: port ...` (dizem se as portas tem power e
   dispositivo).
3. No BIOS/UEFI do PC, ligar **"USB Legacy Support" / "USB Mouse/Keyboard
   emulation"** (a emulacao USB->PS/2): com ela o rato USB entra pelo `pckbd` e
   aparece no `mousemux` mesmo antes de o USB nativo funcionar. Muitos BIOS
   emulam o teclado e deixam o rato de fora -- e isso explica um teclado que
   funciona com o rato parado.

## "So aparece a interface depois de teclar"

O banner de arranque ja avisa: `Tela pode ficar preta ate o desktop` /
`Tempo de carga estimado: ate 5 minutos`. Depois do `vbe_commit` o modo VBE
fica ativo e o **console de texto do kernel deixa de ser visivel** -- o
arranque continua (o `sonda.txt` provou 11 s entre `rc.local started` e a
sonda), mas o ecra fica preto. Se a interface aparecer **so** quando se prime
uma tecla, isso pode ser:

* o BIOS legacy USB a processar a tecla e a libertar o controlador de teclado
  (o `pckbd` so recebe o scancode quando o BIOS o entrega) -- resolve-se com a
  opcao de BIOS do ponto 3 acima; ou
* simplesmente o tempo de carga a coincidir com a tecla (medir sem tocar em
  nada, com relogio).

Para separar as duas, o `sonda.txt` tem agora os tempos todos: a 1a linha do
`boot.log` (`rc.local started`) e a idade de cada ficheiro dizem quanto tempo o
arranque levou de facto.

## Segunda ronda: HP EliteDesk 705 G1 (24-11-2026 19:53)

Maquina AMD (A-series + Radeon R7, BIOS 2014). O `sonda.txt` mostrou:

* `rc-errors.log` **vazio** e `GiroTron: processos: devmand.pid=58
  usbd=presente` -- o erro `/bin/ps` desta imagem ja nao existe;
* `USB experimental selecionado no boot (girotron_usb_controller=auto)` -- o
  controlador pedido fica no registo;
* `at_wini`/`ahci` **indisponivel (238)** e todos os `/dev/c0d*` com `ENXIO`:
  nenhum driver de disco reclamou o controlador nesta maquina (o SATA AMD FCH
  nao sobe com estes drivers), logo so o HDC USB pode servir;
* `desktop.ready` criado **~1 s** depois de o desktop arrancar -- prova de que
  o desktop desenha **sem esperar por nenhuma tecla**;
* a 1a amostra apanhou os registos vazios (o arranque ainda nao chegara la) e o
  rasto dos controladores nao apareceu em lado nenhum do relatorio.

O que muda nesta imagem (para o proximo `sonda.txt` responder sozinho):

1. A **2a amostra** passa a incluir `CONTROLADORES USB (girotron-hdc.log)`,
   `SERVIDOR PCI (girotron-pci-init.log)` e `ERROS DO RC (rc-errors.log)`.
2. O desktop escreve no `boot.log`:
   * `framebuffer WxH bpp=... linha=... bytes=...` -- o que o `/dev/fb0`
     reportou;
   * `primeiro frame escrito no framebuffer (sem esperar por entrada)`;
   * `nenhum evento de teclado em 10 s; N frames escritos no framebuffer`.
   Com estas tres linhas, "o ecra nao mostra" deixa de se confundir com "o
   desktop nao desenhou".
3. O `rc` deixou de ler o trace do PCI ao contrario: `init_complete=0` e
   **sucesso** (convencao da MINIX, `OK=0`); o que prova que o servidor PCI
   correu e a linha `init_complete=` existir em vez de `service callback not
   reached`.

Teste recomendado depois de gravar:

1. Menu **1 (auto)** -- agora tenta EHCI, UHCI, OHCI e so depois xHCI.
2. Se o rato continuar a 0 eventos: menu **4 (OHCI forcado)** e, se necessario,
   menu **5 (EHCI forcado)** / menu **6 (xHCI forcado)**.
3. BIOS: ligar `USB Legacy Support` e `USB Mouse emulation` (faz o rato entrar
   pelo `pckbd`) -- e ver a nota do ecra em
   `_tools/resalvas-intel-amd.md`, secao 3: com o legacy USB ligado o SMM do
   BIOS reprograma o video ao processar teclas, e e isso que faz a interface
   "aparecer ao teclar". Desligar o legacy USB quando o USB nativo funcionar.

## Terceira ronda: HP EliteDesk 705 G1 (24-11-2026 20:46)

O `sonda.txt` desta imagem trouxe uma queixa e tres factos:

* a interface ficou **muito mais instavel**, com congelamentos de uns segundos
  (`o ecra so volta depois de 3-4 s`);
* o `usbd` ficou ativo no **xHCI**, com as 4 portas
  `PORTSC=0x000002a0 pp=1 ccs=0` -- **nenhuma porta com dispositivo**;
* os **quatro** controladores do menu (1 auto, 3 UHCI, 4 OHCI, 5 EHCI, 6 xHCI)
  deram o mesmo: sem rato e sem `/dev/usb_disk*`;
* o ecra continuou a **so aparecer ao teclar**.

O primeiro ponto era a instrumentacao desta imagem: o comando `sonda` corre
**dentro do processo da interface** e faz `open()`/`DIOCFLUSH`/montagem de
volumes (`sonda_write_probe`, `sonda_mount_probe`) -- operacoes que num UHCI
podem levar dezenas de segundos. Cada relatorio bloqueava o ciclo; a 2a amostra,
que o proprio ciclo escrevia 12 s depois, fazia o mesmo sem o utilizador pedir
nada. Mais linhas de registo (as do framebuffer) so agravaram isto.

O segundo/terceiro pontos nao tinham explicacao possivel no relatorio: as
mensagens dos tres HCDs USB 2.0 (`EHCI: ...`, `OHCI: ...`, `UHCI: ...`) sao
escritas com `printf()`, que vai para o `stdout` do servico, e **so o que passa
por `USB_MSG()` chega a `/var/run/girotron-hdc.log`** (o xHCI sempre usou
`USB_MSG`, e por isso tem la todas as linhas). Sem as linhas dos tres
controladores, "o xHCI nao tem portas" nao dizia se o EHCI existia nesta
maquina.

O que muda nesta imagem (24-11-2026b):

1. **A sonda corre num processo filho.** O comando `sonda` faz `fork()` e o
   filho escreve o relatorio (1a amostra + 2a amostra) em
   `/var/run/girotron-clipboard.txt`; o ciclo principal so recolhe o ficheiro
   com `waitpid(..., WNOHANG)` quando o filho termina. Durante os segundos da
   sonda a janela pode demorar a mostrar o relatorio, mas **o ecra nunca deixa
   de responder**.
2. **Os tres HCDs USB 2.0 escrevem no painel** (`printf()` -> `USB_MSG()` em
   `ehci.c`, `ohci.c`, `uhci.c`): o proximo relatorio diz, para cada um, se o
   controlador existe (`no PCI class 0x0c0320 controller found` quando nao) e
   onde parou (`found PCI .. class ..`, `BAR0 ...`, `root port(s)`).
3. Nota de leitura: a linha `nenhum evento de teclado em 10 s` **nao** prova que
   o desktop esta vivo ou morto -- so e escrita se o utilizador nunca tiver
   premido uma tecla. Nesta ronda o desktop estava vivo (respondeu ao comando
   `sonda` e escreveu a 2a amostra) sem essa linha no `boot.log`.

### Ronda de 2026-11-24d: porque razao o USB nunca aparecia

O relatorio das 22:02 desmentiu as hipoteses anteriores e mostrou a causa:

* `xHCI: legacy support at 0x0500 ownership 0x00010401` seguido de
  `legacy handoff completed in 1 ms`: o BIOS **largou** o controlador (o bit 16
  do USBLEGSUP ficou a 0). O handoff nao era o problema;
* as 4 portas em `PORTSC=0x000002a0` = `pp=1 ccs=0 pls=5` -- todas em
  **RxDetect**, ou seja vazias;
* `no PCI class 0x0c0320/0x0c0310/0x0c0300 controller found`: esta maquina AMD
  nao expoe **nenhum** controlador USB 2.0. Nao e filtro: o ACL do `usbd`
  (`/etc/system.conf.d/usbd`, `pci class 0c/03/00,10,20,30`) ja inclui as
  quatro classes.

Conclusao: **o driver ficava sempre com o primeiro xHCI**. Numa APU AMD e comum
haver dois (um na APU, outro no chipset): o `usbd` inicializa o primeiro -- que
pode estar vazio -- e nunca olha para o segundo, onde estao o teclado, o rato e o
pendrive. O teclado e o rato continuavam a responder porque o BIOS os emula em
PS/2 (`pckbd`), o que dava a impressao de "USB a funcionar pela metade".

O que muda nesta imagem (24-11-2026d):

1. **Inventario PCI dos controladores USB**, escrito antes de escolher o HCD:
   `USBD: USB[0] 00:14.0 xHCI class 0c0330 id 1022:15e0` e
   `USBD: 2 PCI USB controller(s) visible`. Acaba o "nao se sabe se existe".
2. **Todos os xHCI sao candidatos**: `xhci_pci_init_candidate` percorre-os e fica
   com o que tem uma porta com dispositivo; se nenhum tiver, mantem o primeiro e
   escreve `xHCI: no xHCI controller reports a device; keeping controller 0`.
3. **As portas sao relidas ate 400 ms depois do arranque** (o power-up nao e
   instantaneo): `xHCI[0]: port 1 PORTSC=0x... pp=1 ccs=1 ped=1 pls=0 speed=3`.
   `ccs=1` = dispositivo ligado; `pls=5` com `ccs=0` = porta vazia.
4. **O endereco PCI passa a ser o real** (`pci_slot_name`), nao o indice da
   tabela do ddekit: o `00:00.0` do relatorio das 22:02 era o indice 0.
5. **Aviso de entrada parada de 30 em 30 s** no `boot.log`:
   `entrada sem eventos ha 40 s; N frames escritos no framebuffer`. Frames a
   subir com teclas a zero = interface viva e entrada morta (o "trava" que se ve
   quando o BIOS remexe as portas USB).

Teste recomendado depois de gravar:

1. Menu **1 (auto)**. Abrir o `sonda.txt` e ler, por esta ordem:
   `USBD: N PCI USB controller(s) visible` -> `USBD: USB[n] ...` ->
   `xHCI: candidate ...` -> `xHCI: using controller ...` / `no xHCI controller
   reports a device`.
2. Se o relatorio listar **dois** controladores e o escolhido tiver `ccs=0` em
   todas as portas, o dispositivo esta no outro: mudar o teclado/rato/pendrive
   para uma porta desse controlador (as portas USB 3.0 azuis e as USB 2.0 pretas
   podem estar em controladores diferentes) e repetir o menu 1. Basta **uma**
   porta com `ccs=1` para o `usbd` passar a usar esse controlador.
3. Se so existir **um** controlador e todas as portas estiverem `ccs=0` com os
   dispositivos ligados, o problema esta no BIOS (legacy USB a esconder as
   portas) e nao no driver: desligar "Legacy USB Support"/"XHCI Hand-off" na
   BIOS e repetir. O relatorio dira se `ccs` passou a 1.

Validado em QEMU com esta imagem (`_tools/test-results/diagc-runtime.*`):

* o desktop arranca **uma vez** e fica vivo 97 s sem uma unica tecla
  (`GiroTron Desktop: nenhum evento de teclado em 10 s` no serial);
* o unico delta entre as duas capturas (`step01`/`step02`) e um digito do
  relogio da barra (`bbox (116,10)-(121,17)`) -- prova de que o ciclo continua a
  desenhar e a escrever no framebuffer;
* o xHCI enumera o teclado e o rato USB do QEMU (`xHCI root port connected` x2,
  `HCD: requesting device descriptor`).

Validado em QEMU com a imagem `20261124d` (`_tools/test-results/diagd-runtime.*`;
imagem `girotron-15b-usb-controllers-20261124d.img`, SHA-256
`657ceeb0504f51d941ba804f3396f08f1f81de20da37ef08229df9f6a2468450`):

* `USBD-TRACE: xHCI root-port scan active`, `xHCI root port connected` x2 e
  `HCD: requesting device descriptor`: o xHCI continua a enumerar teclado e rato
  com a escolha por candidato e a espera de 400 ms -- sem regressao;
* desktop pronto aos 97 s (156 s de corrida) e `problem_lines=[]`;
* o unico delta entre `step01` e `step02` e um digito do relogio
  (`bbox (116,10)-(127,17)`): o ciclo escreve frames com a entrada parada.

Nota: as linhas `USBD: USB[n] ...` e `xHCI[n]: port ...` vao para
`/var/run/girotron-hdc.log` (via `USB_MSG`), que o QEMU nao expoe. No PC real
aparecem no `sonda.txt`, em `CONTROLADORES USB (girotron-hdc.log)`.

### Ronda de 2026-11-24e: o scan PCI so via o PRIMEIRO controlador

O relatorio das 23:07 trouxe o inventario novo e resolveu o caso:

```
USBD: USB[0] 0.16.0 xHCI  0c0330 id 1022:7814     (00:10.0)
USBD: USB[1] 0.16.1 xHCI  0c0330 id 1022:7814     (00:10.1)
USBD: USB[2] 0.18.0 OHCI  0c0310 id 1022:7807     (00:12.0)
USBD: USB[3] 0.18.2 EHCI  0c0320 id 1022:7808     (00:12.2)  <- portas USB 2.0
USBD: USB[4] 0.19.0 OHCI  0c0310 id 1022:7807
USBD: USB[5] 0.19.2 EHCI  0c0320 id 1022:7808
USBD: USB[6] 0.20.5 OHCI  0c0310 id 1022:7809
USBD: 7 PCI USB controller(s) visible
...
EHCI: no PCI class 0x0c0320 controller found      <- MENTIRA: existem 2
```

Sete controladores (FCH AMD Bolton/Kaveri: 2 xHCI + 3 OHCI + 2 EHCI) e nenhum
EHCI/OHCI encontrado pelo driver. A causa estava no scan, nos quatro HCDs:

```c
pci = ddekit_pci_find_device(bus, device, function, pci);   /* ANTES */
*bus = *device = *function = DDEKIT_PCI_ANY_ID;             /* ...reset depois */
```

O ddekit devolve `bus/device/function` como **indice de tabela** e compara-os com
o registo do dispositivo seguinte (`*slot == dev->slot || *slot == ANY`). Com os
valores do dispositivo anterior (0/0/0), a procura do "proximo" nao casa com
nenhum e devolve NULL: **o scan examinava so o dispositivo 0 da tabela**. Como o
indice 0 era o xHCI, o EHCI e o OHCI (onde estao o teclado, o rato e o pendrive,
nas portas USB 2.0) nunca eram tentados -- e um pendrive so pode aparecer em
`/dev/usb_disk*` se o controlador em que esta for inicializado.

O que muda nesta imagem (24-11-2026e):

1. **Reset das coordenadas antes de pedir o dispositivo seguinte** nos quatro
   `*_find_pci_device()`: o scan percorre a tabela inteira.
2. **O `auto` fica com o primeiro controlador que tem dispositivo**
   (`ehci reports 2 port(s) with a device`), em vez do primeiro que apenas
   inicializa; quando nenhum tem, mantem o primeiro e diz
   `no controller reports a device; keeping ehci`.
3. `ehci/ohci/uhci/xhci_connected_devices()` contam as portas com `ccs=1`.
4. O inventario passa a nomear o **EHCI** (progif 0x20) em vez de "USB-other".

Como confirmar no proximo `sonda.txt`:

* `USBD: 7 PCI USB controller(s) visible` (o numero real da maquina) e as
  linhas `USB[n]`;
* `EHCI: found PCI 0.18.2 class 0c0320 id 1022:7808` (agora aparece) seguido de
  `EHCI: port n status ... connected` e `EHCI: controller ready, 6 root port(s),
  N connected`;
* `ehci reports N port(s) with a device` com N > 0 -> e este o controlador
  ativo; `USBD: active host controller: ehci`;
* depois: `usb_disk` no `rc` (`USB HDC disk scan wait=... usb_disks=1`) e o
  HDC a montar a particao 0xDA.

Se o pendrive estiver numa porta **azul (USB 3.0)** so o xHCI o ve: nesse caso o
`auto` escolhe o EHCI (tem o teclado/rato) e o disco nao aparece. Mover o
pendrive para uma porta USB 2.0, ou arrancar com
`girotron_usb_controller=xhci` (opcoes de arranque editaveis no menu do
carregador).

### Ronda de 2026-11-25g: a enumeracao morria no primeiro GET_DESCRIPTOR

Com o scan PCI corrigido o pendrive passou a ser **visto**: `xHCI root port
connected` x2, `xHCI: device addressed and slot enabled`, `xHCI: control transfer
submitted` -- e mais nada. Nem o aviso de timeout aparecia, o que so pode
acontecer se o *worker* estiver preso.

O `xhci_worker` fazia duas coisas: bombeava os eventos **e** fazia o scan das
portas. O evento de ligacao faz o nucleo do HCD enumerar de forma **sincrona**
nessa thread, e essa enumeracao espera pela conclusao da transferencia -- que so
o mesmo worker podia entregar. *Deadlock*: a enumeracao morria no primeiro
`GET_DESCRIPTOR` e o `usbd` ficava sem dispositivos (sem `/dev/usb_disk*`). O
UHCI ja documentava o padrao correcto: *"The scan runs in its own thread because
the HCD core starts a synchronous enumeration from the connected event"*.

Correcao: o scan do xHCI passa a ter thread propria (`xhci-port`, ciclo de
200 ms) e o `xhci_worker` fica apenas com os eventos e os timeouts. Os marcos da
enumeracao passaram tambem a `usbd_trace` (chegam ao serial), porque o `USB_MSG`
so vai para `/var/run/girotron-hdc.log`: `device addressed and slot enabled`,
`control transfer submitted`, `transfer event not for the pending transfer`,
`transfer timed out`.

## Como ler o resultado

| O que aparece | Onde esta o problema |
|---|---|
| `pci` nunca chega a `ativo` / `REGISTO DE ARRANQUE` com `tempo esgotado` | arranque do PCI (ver `PATCH-PENDENTE-rc-sonda.md`, P2/P3) |
| `nos /dev/c0d*p* EXISTEM mas nenhum abre para I/O (... ENXIO ...)` | nao ha driver de disco: o at_wini nao subiu |
| `usbd nao esta ativo` + `devmand-debug.log` com erros | enumeracao USB (usbd/HCD) |
| `usbd ativo` mas sem `/dev/usb_disk*` e `RESIDUOS DE TIMEOUT` com `dd` | `usb_storage` lento: os timeouts do varrimento 0xDA sao curtos |
| `volume utilizavel em ... (N gravaveis)` mas o Eolita nao grava | escrita (F8/DIOCFLUSH) e nao arranque |

## Validar

    # contrato do codigo (28 testes, sem MINIX nem QEMU)
    py -3 _tools/tests/test_girotron_sonda.py

    # imagem: marcadores da sonda e do relogio dentro do RAM-root
    sh _tools/Verify-GiroTron-Final-Image.sh _tools/downloads/<imagem>.img

    # interface: arranca em QEMU, guarda capturas e prova que o relogio anda
    py -3 _tools/Run-GiroTron-QEMU-Image.py --image <imagem> \
        --prefix _tools/test-results/<nome> --sendkeys 'sleep:8,sleep:8' --shots
    py -3 _tools/Check-GiroTron-Taskbar-Clock.py \
        _tools/test-results/<nome>.step01.ppm \
        _tools/test-results/<nome>.step02.ppm

O ultimo par desenha a barra de tarefas em ASCII (os digitos do relogio ficam
legiveis no terminal) e conta os pixels que mudaram entre as duas capturas.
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