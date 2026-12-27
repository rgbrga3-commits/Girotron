# Ressalvas Intel vs AMD (diario de divergencias de hardware)

Documento vivo. Regista o que **so** acontece num fabricante e o que os testes
reais ja provaram, para nao repetir diagnosticos e para nao confundir "o driver
esta mal" com "o chipset entrega o hardware de outra maneira".

Os relatos abaixo sao historicos e especificos das sondas/imagens citadas. A
imagem R46 nao foi validada em computador fisico; nao inferir que uma limitacao
foi resolvida ou reproduzida nela sem nova sonda. Estado atual:
[limites.md](../limites.md).

Maquinas de teste reais (imagens 15b, sonda do desktop):

| # | Maquina | Data | Resultado resumido |
|---|---------|------|--------------------|
| A | AMD 970A class (xHCI AMD `vendor 0x1022`) | 2026-11-24 19:13 | arranque completo; `pci=ativo`; `at_wini=ativo (ahci)`; `usbd` vivo com xHCI **sem uma porta com dispositivo**; rato 0 eventos; nenhum `/dev/usb_disk*` |
| B | **HP EliteDesk 705 G1** (AMD A-series + Radeon R7, BIOS 2014) | 2026-11-24 19:53 | arranque completo; `pci=ativo`; **`at_wini`/`ahci=indisponivel (238)`**; `usbd` vivo, `devmand-debug.log` vazio, nenhum `/dev/usb_disk*`; rato 0 eventos; **ecra so aparece depois de teclar** |

## 1. Controladores USB

| Tema | Intel | AMD (FCH/Kaveri/Ryzen) | Consequencia no GiroTron |
|---|---|---|---|
| Port routing USB2 | registos `XUSB2PR`/`USB3PRM` (offset 0xd0/0xd4); o driver escreve-os | sem `XUSB2PR`: o encaminhamento e decidido pelo BIOS/chipset | no AMD o xHCI pode inicializar e **nao ver uma unica porta**; `xHCI: Intel port routing not applicable (vendor 0x1022)` e a pista |
| Controlador USB 2.0 | UHCI (USB 1.1) + EHCI | **OHCI** (USB 1.1) + EHCI | o `auto` **nao lhes toca**: transportam a emulacao PS/2 do BIOS que o desktop le (ver §1.1) |
| xHCI | Intel reencaminha as portas ao escrever `XUSB2PR` | precisa que o BIOS as tenha entregue | sem portas no xHCI a pilha USB parece morta sem mensagem: por isso o xHCI passou a **listar `PORTSC` de todas as portas** |

Experiencias:

* `girotron_usb_controller=auto` (imagem `sonda-p0`, maquina A) escolhia o
  **xHCI** e ficava-se por ali: `root-port scan active` e depois nem uma linha de
  porta -- porque a enumeracao corria na thread do anel de eventos (ver §1.1).
* As entradas de menu `3 - USB forcado UHCI`, `4 - OHCI`, `5 - EHCI`,
  `6 - xHCI` existem exatamente para separar "o HCD nao existe" de "o HCD existe
  e nao ve portas". Testar o menu certo com o `sonda.txt` responde em minutos,
  mas as 3/4/5 transportam a emulacao PS/2 do BIOS: esperar input morto.

### 1.1 Ate 2026-11-25 o `auto` matava o input (nao repetir)

As imagens de 2026-11-24e a 2026-11-25h tentaram o `auto` a percorrer a tabela
PCI e a escolher um controlador com dispositivos. Nessas versoes o `usbd`
**inicializava e resetava as portas dos dois EHCI e dos tres OHCI** -- os mesmos
que o BIOS usa para a emulacao PS/2 do teclado e do rato que o desktop le em
`kbdmux`/`mousemux`. Resultado no PC real: input morto e interface inutilizavel
4-5 s depois do arranque, com qualquer `girotron_usb_controller`.

Regras a partir da imagem `20261125j` (codigo em `usbd_i386.c`):

* o `auto` **so** escolhe o xHCI. EHCI/UHCI/OHCI estao marcados `bios_owned` e
  sao ignorados, com aviso no painel; continuam forcaveis (menu 3/4/5 ou
  `girotron_usb_legacy=1`) e nesse caso o usbd avisa que o input pode morrer.
* enquanto o EHCI/OHCI deste usbd nao fizerem transferencias
  (`ehci_setup_stage()`: "queue not built yet") e nao souberem devolver as portas
  ao BIOS, toma-los nao pode dar nada alem de input morto.

### 1.2 Porque a enumeracao xHCI parava em "requesting device descriptor"

A sondagem das portas (`xhci_scan_port` -> `hcd_handle_event` ->
`hcd_enumerate`) **bloqueia** ate as transferencias de controlo do dispositivo
terminarem. Quando corria na mesma thread que le o anel de eventos, a
enumeracao ficava a espera de um evento que so essa thread podia entregar: no
serial via-se `HCD: requesting device descriptor` e depois silencio, e o timeout
de 5 s tambem nunca disparava (a thread que o conta era a mesma).

Correccao (imagem `20261125k`):

* `xhci_worker` passou a ser so o anel de eventos (leitura, ERDP, timeout);
* `xhci_port_worker` (thread `xhci-port`) faz a sondagem e a enumeracao;
* as conclusoes sao despachadas **fora** do `event_lock`
  (`xhci_dispatch_pending`), porque `hcd_device_continue` pode submeter a
  transferencia seguinte, esperar por um comando ou bloquear;
* o codigo de conclusao (`1=OK`, `13=short`, ...) e o timeout passam a sair no
  serial e no painel, para nao ser preciso correr a sonda.

### 1.3 O worker de eventos do xHCI deixa de ser acordado (2026-11-26)

O ensaio `k` parava no primeiro `GET_DESCRIPTOR`, sem evento e sem timeout.
A instrumentacao das imagens `m`/`n` provou que o `xhci_worker` arranca, faz
uma iteracao, e **nunca regressa do `ddekit_thread_msleep(5)`** da segunda --
no momento em que a `hcd_device_thread` (prioridade 2) comeca a enumerar.

Causa: no libddekit, `ddekit_thread_msleep()` depende de
`_ddekit_thread_wakeup_sleeping()`, que so a `dispatcher_thread` (prioridade 0,
"runs only when no other ddekit thread is ready") chama ao receber uma
mensagem/CLOCK. Assim que a enumeracao corre, o worker deixa de ser acordado:
ninguem le o anel de eventos, o evento de conclusao nao chega e o timeout
(contado pelo worker) tambem nao.

Nao e `O_NONBLOCK` no `usbd.c` (a ronda `l`, com o terminal aberto por
mensagem, reproduziu o mesmo silencio) nem o controlador. Provas:
`_tools/test-results/diagm-runtime.serial.log` e
`_tools/test-results/diagn-runtime.serial.log`; opcoes de correcao em
`continuar-projeto.md`, seccao "2026-11-26 (rondas l-m-n)". A opcao
recomendada e processar o anel de eventos na propria thread que espera pela
transferencia -- o padrao que o `xhci_command()` e o UHCI ja usam com sucesso.

### 1.4 A enumeracao xHCI destravou com duas correcoes (2026-11-26)

Depois de provar que o worker de eventos nao acorda (1.3), a enumeracao passou
a processar o anel na propria thread que espera (`xhci_wait_transfer()` em
`xhci.c`, chamado por `xhci_submit_control()` e `xhci_submit_bulk()`). Com isso
o `GET_DESCRIPTOR` completou, mas o `SET_ADDRESS` ficou preso:

* `hcd_urb_scheduler_task()` (`hcd_schedule.c`) usava
  `ddekit_sem_down_timed()`, que **nao esta implementado** no libddekit deste
  port (`semaphore.c`: `ddekit_panic("not implemented!")`). O scheduler
  entregava o primeiro URB e morria; o seguinte nunca era entregue. Passou a
  usar `ddekit_sem_down()`.

Resultado em QEMU (imagem `girotron-15b-usb-controllers-20261125p.img`,
SHA-256 `b1d2ea4fe21ba0ecf9edb24ad78803a33022edc16b147c0e0f70c62063524f71`):
teclado, rato e pendrive enumeram; `devmand` lanca `usb_keyboard2` e
`usb_disk2` (major 65) e o desktop mantem-se vivo (`problem_lines=[]`).
Evidencias: `_tools/test-results/diagp-runtime.*` (HID) e
`diagps-runtime.*` (pendrive); detalhe em `continuar-projeto.md` (rondas o/p).

## 2. Armazenamento

| Tema | Intel | AMD HP EliteDesk 705 G1 | Consequencia |
|---|---|---|---|
| SATA | `ahci` sobe (`at_wini=ativo (ahci)`) na maquina A | `at_wini` e `ahci` devolvem **238** e nao sobem | sem driver nenhum os nos `/dev/c0d*` do MAKEDEV existem mas todos dao **ENXIO (errno 6)**; nao ha volume nem para o Eolita |
| Efeito no HDC | SATA disponivel como reserva | SATA **nao** disponivel: so o HDC USB pode servir | o `sonda` diz `Blocos: 0 abriram; 6 sem driver (ENXIO)` |

Notas para o proximo `sonda.txt`:

* `238` e o codigo devolvido pelo `service up` (o mesmo numero no
  `girotron-at-wini.status`); registe-se sempre `retorno` **e** `exit` para o
  distinguir de um driver que arrancou e morreu.
* Um `ENXIO` em todos os nos de bloco **nao** e um problema de Makedev: e a
  mensagem de que nenhum driver de disco reclamou o controlador.

## 3. BIOS legacy USB e o ecra que so aparece depois de teclar

Depois do `vbe_commit` o console de texto do kernel deixou de ser visivel (o
banner avisa: `Tela pode ficar preta ate o desktop`). Nas duas maquinas o
`desktop.ready` foi criado **~1 s** depois de o desktop arrancar e o
`taskbar_clock_tick()` marca `dirty` a cada segundo: **o desktop desenha sem
esperar por nenhuma tecla**. O que depende de uma tecla e o **BIOS**:

* com `USB Legacy Support`/`USB Mouse emulation` ligados, o SMM do BIOS trata
  as teclas e, ao faze-lo, **volta a programar o modo de video**: o framebuffer
  escrito pelo desktop so se torna visivel nesse instante -- e a interface
  "aparece ao teclar";
* o mesmo mecanismo explica um **teclado que funciona com o rato parado**: o
  BIOS emula o teclado e deixa o rato de fora (ou o rato esta numa porta que o
  BIOS nao emula).

Regras praticas:

1. Ligar `USB Legacy Support` **e** `USB Mouse emulation` enquanto o USB nativo
   nao estiver bom: e o que faz o rato entrar pelo `pckbd`/`mousemux`.
2. Quando o USB nativo funcionar, **desligar o legacy USB**: deixa de haver SMM
   a reprogramar o video e a interface aparece de imediato.
3. Nunca concluir "o desktop esta parado" sem o `boot.log`: as linhas novas
   `framebuffer WxH bpp=...`, `primeiro frame escrito no framebuffer (sem
   esperar por entrada)` e `nenhum evento de teclado em 10 s; N frames
   escritos` separam **nao desenha** de **o ecra nao mostra**.

## 5. Ler o trace do servidor PCI (OK=0 e sucesso)

O `drivers/bus/pci/pci.c` escreve o rasto com `pci_init_trace(nome, valor)`,
onde o **valor e o codigo de erro da MINIX**: `OK = 0`. Ou seja:

```
callback_entered=0     -> o callback correu (0 = OK), nao falhou
sys_getmachine=0       -> OK
apic_enabled=0         -> o APIC esta desligado (valor real, nao erro)
pci_intel_init=0       -> OK
init_complete=0        -> o servidor PCI chegou ao fim (0 = OK)
```

A primeira leitura do `sonda.txt` de 2026-11-24 interpretou `init_complete=0`
como falha e foi um falso alarme. O que prova que o servidor PCI **nao** correu
e o ficheiro continuar a dizer `service callback not reached` (o texto que o
`rc` escreve antes de lancar o servico). O `rc` passou a registar
`init_complete` pela presenca da linha, em vez de procurar `=1`.

Nota Intel vs AMD dentro do mesmo trace: `pci_intel_init()` e o caminho de
inicializacao **especifico de controladores PCI Intel**. Num AMD ele corre e
sai em OK sem fazer nada (o `printf` de aviso so aparece para controladores
desconhecidos), o que explica porque o mesmo codigo se comporta de forma
diferente nos dois fabricantes sem estar errado.

## 6. O que pedir a cada amostra da sonda (dados minimos)

* `CONTROLADORES USB (girotron-hdc.log)` -- quais os HCDs tentados, qual ficou
  ativo, `PORTSC` de cada porta do xHCI. A 2a amostra da sonda passou a
  incluir isto (na 1a ainda esta vazio, porque o arranque nao chegou la).
* `SERVIDOR PCI (girotron-pci-init.log)` -- a presenca da linha
  `init_complete=` prova que o servidor PCI correu ate ao fim (o valor e o
  codigo de erro: `0` = OK).
* `FIM DO REGISTO DE ARRANQUE` -- ja inclui as linhas do desktop (frames).
* `Rato: ... eventos=N destes USB HID=N PS/2=N` -- o unico numero que prova o
  rato: `mousemux` aberto com `eventos=0` e ausencia de eventos, nao de ficheiro.

## 7. AMD sem controladores USB 2.0: o filtro tem de o dizer

Sintoma no HP EliteDesk 705 G1 (24-11-2026 20:46): o `usbd` fica **ativo no
xHCI**, as 4 portas do xHCI reportam `PORTSC=0x000002a0 pp=1 ccs=0` (nenhuma com
dispositivo) e o teclado funciona -- pelo legacy USB do BIOS, nao pelo driver.
Os tres controladores USB 2.0 falharam **sem escrever uma linha**.

A cegueira era mecanica: `ehci.c`, `ohci.c` e `uhci.c` escreviam os diagnosticos
com `printf()`, que vai para o `stdout` do servico `usbd`. O ficheiro que a
sonda e o painel mostram (`/var/run/girotron-hdc.log`) recebe **apenas** o que
passa por `USB_MSG()` -- que acrescenta `USBD: ` e chama `usbd_diag_msg()`. O
xHCI sempre usou `USB_MSG`; por isso o relatorio tinha as portas do xHCI e nem
uma linha dos outros tres. Agora os tres passaram a usar `USB_MSG`.

Como ler o proximo relatorio:

* `USBD: USB[0] 00:14.0 xHCI class 0c0330 id 1022:15e0` (e
  `USBD: N PCI USB controller(s) visible`) -> o inventario. **Esta e a linha
  decisiva**: se so aparecer um controlador e for xHCI, a maquina nao tem USB
  2.0 por hardware; se aparecerem dois, o dispositivo pode estar no que nao foi
  escolhido.
* `EHCI: no PCI class 0x0c0320 controller found` (idem `0x0c0310` no OHCI,
  `0x0c0300` no UHCI) -> a maquina **nao expoe** esse controlador. O ACL do
  `usbd` inclui as quatro classes (`pci class 0c/03/00,10,20,30`), portanto esta
  ausencia e real e nao um filtro de permissoes.
* `EHCI: found PCI 00:10.1 class 0c0320 id ....:.... (ddekit b/d/f)` -> existe.
  O primeiro campo e o **endereco PCI real** (`pci_slot_name`); o `(ddekit ...)`
  e o indice na tabela do ddekit e serve so para conferir. Antes de
  2026-11-24d o relatorio mostrava esse indice como se fosse o endereco (foi
  assim que apareceu `00:00.0` para o xHCI, que nao e o endereco dele).
* `xHCI: candidate 0 is 00:14.0 ...` + `xHCI: using controller 0 (2 port(s) with
  a device)` -> qual dos xHCI ficou ativo e porque.
* `xHCI: no xHCI controller reports a device; keeping controller 0 (...)` ->
  nenhum xHCI tem dispositivo: ou os dispositivos estao noutro controlador, ou
  o BIOS os esta a esconder (legacy USB).
* `CCS`/`PLS` do xHCI: `ccs=1` = dispositivo ligado nessa porta; `ccs=0` com
  `pls=5` = porta vazia em RxDetect; `ccs=0` com `pls=3`/`pls=4` = porta
  suspensa/desligada (merece desconfianca).

### 7.1 O scan PCI so via o primeiro controlador (corrigido em 2026-11-24e)

O inventario do relatorio das 23:07 mostrou `7 PCI USB controller(s) visible`
(2 xHCI `1022:7814`, 3 OHCI `1022:7807`, 2 EHCI `1022:7808`) e, ao mesmo tempo,
`EHCI: no PCI class 0x0c0320 controller found`. Nao era o BIOS nem o ACL: os
quatro `*_find_pci_device()` pediam o dispositivo seguinte com as coordenadas do
anterior, e o ddekit -- que as usa como **indice de tabela** e so continua
quando sao `ANY` -- devolvia NULL. O scan via apenas o indice 0 (o xHCI), pelo
que o EHCI (portas USB 2.0, teclado, rato e pendrive) e os OHCI nunca eram
tentados. Corrigido: as coordenadas sao repostas **antes** da chamada. O `auto`
passou tambem a preferir um controlador **com** dispositivos
(`ehci reports 2 port(s) with a device`) em vez do primeiro que apenas
inicializa.

Nota para o Intel: nestas maquinas os controladores USB 2.0 existem quase sempre
(EHCI+UHCI) e o `auto` (EHCI -> UHCI -> OHCI -> xHCI) encontra-os; a mensagem
"no PCI class ..." no `sonda.txt` e o que distingue os dois casos.

## 8. NAO FAZER: tomar o EHCI/OHCI ao BIOS (regressao de 2026-11-24e a 2026-11-25h)

Sintoma (PC real, 2026-11-25): a interface do GiroTron **congela 4-5 s depois de
arrancar**, com qualquer `girotron_usb_controller` (auto/xhci/ehci/ohci/uhci), e
a sonda deixa de poder ser executada. Voltar a imagem
`girotron-15b-usb-controllers-20261124d.img` resolve.

Causa: nessas imagens o scan PCI dos quatro HCDs passou a percorrer a tabela toda
(o reset de `bus/device/function` foi movido para **antes** da chamada ao
`ddekit_pci_find_device`) e o `auto` passou a inicializar/desinicializar
controladores ate encontrar um com dispositivos. Na maquina AMD (FCH com
2 xHCI + 3 OHCI + 2 EHCI) isso fez o `usbd` inicializar e **resetar as portas dos
dois EHCI e dos tres OHCI** -- exatamente os controladores que o BIOS usa para a
emulacao PS/2 do teclado e do rato que o desktop le em `kbdmux`/`mousemux`. O SMM
do BIOS perde o estado das portas, o input morre e o desktop fica inutilizavel.

Regra a respeitar: **enquanto o EHCI/OHCI deste usbd nao implementarem
transferencias** (`ehci_setup_stage()` diz "queue not built yet" e
`ehci_read_data()` devolve `HCD_READ_ERR`), o `usbd` nao pode tomar esses
controladores num arranque normal. Na imagem 15b o `auto` fica com o primeiro
controlador que inicializa e, naquela maquina, isso e o xHCI (o EHCI/OHCI nem sao
encontrados, porque o scan para no primeiro dispositivo da tabela do ddekit).
Esse e o estado da imagem `d`, que funciona.

Se for preciso voltar a mexer no assunto: implementar primeiro as transferencias
do EHCI e testar com o teclado/rato USB **fora** da emulacao PS/2 do BIOS
(`Legacy USB Support` desligado), nunca no arranque de producao.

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