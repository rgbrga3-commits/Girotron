# Princípio da interface: os itens alvo são importantes, nunca bloqueantes

> Este documento descreve o contrato e decisões de interface. Não é prova de
> que teclado/mouse USB funcionem na R46 em hardware físico; esse estado está
> em [limites.md](./limites.md).

Documento vivo, com a mesma autoridade das "Ressalvas Intel vs AMD"
(`_tools/resalvas-intel-amd.md`). Regista uma regra de produto que já custou
uma interface preta no HP e que não se pode repetir.

> Regras gerais do projeto (logs em ficheiro por componente, nada bloqueante,
> registo do que deu e do que falhou): **`PROCEDIMENTO-GERAL.md`**, §1 R1–R3.
> Este documento é a aplicação dessas regras à interface.

## 1. O que significa "não é opcional"

Quando um item alvo é marcado como **"não é opcional"**, isso diz que ele é
**importante para o objetivo** — não que ele seja uma **condição de arranque**.

Confundir as duas coisas foi o defeito: o rato era tratado como "não opcional"
no sentido errado (sem ele a interface não abria), quando o que se quer é o
oposto:

* **Importante**: sem o rato (e sem o teclado) o utilizador não navega nada —
  a interação é o objetivo da interface. Perder a entrada degrada fortemente o
  produto e é um erro a corrigir;
* **Não bloqueante**: a ausência da entrada **nunca** pode impedir a interface
  de existir, de desenhar ou de responder. O ecrã tem de aparecer com o estado
  real ("entrada indisponível"), e voltar a tentar.

Regra escrita, para não voltar a errar:

> Um dispositivo de **entrada** (teclado, rato, mux de entrada) é importante
> **e nunca bloqueante**. Um dispositivo de **saída** (framebuffer) é
> importante **e bloqueante** — sem ele não há interface para degradar.

## 2. A regra aplicada ao desktop (`girotron_desktop.c`)

| Dispositivo | Papel | O que o desktop faz | O que o desktop **não** faz |
|---|---|---|---|
| `/dev/fb0` (framebuffer) | saída, essencial | espera até 300 tentativas (o serviço de vídeo pode subir tarde) e falha se não houver resolução mínima | não desenha num ecrã que não existe |
| `/dev/kbdmux` (teclado) | entrada, importante | tenta abrir no arranque e **reabre** a cada 5 s enquanto faltar | **não** impede o arranque, não faz o desktop sair |
| `/dev/mousemux` (rato) | entrada, importante | idem, com o mesmo ciclo de reabertura | idem |

Concretamente:

* `open_input_devices()` devolve **0** mesmo quando `/dev/kbdmux` não abre
  (antes devolvia `-1` e era esse `-1` que prendia o arranque);
* `wait_for_desktop_devices()` só espera pelo **framebuffer**; a entrada é
  tentada uma vez, em regime de melhor esforço, e nunca entra na condição de
  sucesso;
* `try_reopen_input_devices()` é chamado pelo ciclo principal a cada 5 s
  enquanto faltar teclado ou rato — a interface recupera sem reiniciar e sem
  perder os fds que já estão bons;
* um `input_failed` (por exemplo, ao voltar do console) fica **no registo** e
  não fecha o desktop;
* o `select()` aceita o caso "sem entrada nenhuma" (espera 50 ms e repete), pelo
  que o relógio da barra e os estados dos serviços continuam a marcar `dirty` e
  o ecrã continua a atualizar-se.

## 3. O mesmo princípio no arranque (`girotron_x86.rc`)

O `rc` já escreve sempre no ficheiro de registo **antes** do eco no terminal, e
o `terminal_echo` desliga-se sozinho quando o terminal enche. A regra é a mesma:
**o diagnóstico nunca bloqueia o arranque** — se o terminal (ou a série) não
aceitar a escrita, o diagnóstico continua a existir em
`/var/run/girotron-boot.log`, que é a fonte do `sonda.txt`.

## 4. Histórico: o "trava aos 300"

Sintoma relatado no PC real: **a interface trava sempre que o registo chega a
"300"**. O registo (`/var/run/girotron-boot.log`) escrevia de segundo a segundo:

```
GiroTron Desktop: aguardando framebuffer e entrada (rato incluido):
    tentativa 10/300, errno 6: Device not configured
... (300 tentativas, sleep(1) entre cada uma = 300 s)
GiroTron Desktop: framebuffer/entrada indisponivel apos 300 tentativas
```

Causa: o `/dev/kbdmux` não abria (errno 6, `ENXIO`) — o `usbd` tinha tomado as
portas e a emulação PS/2 do BIOS tinha morrido —, `open_input_devices()`
devolvia `-1`, o laço do framebuffer repetia 300 vezes e depois **desistia**:
`girotron_desktop()` fazia `goto fail` e **o desktop saía**. Sem desktop não há
quem desenhe nem quem leia o teclado: a interface ficava preta para sempre, e o
utilizador só via "300" no registo.

É o mesmo mecanismo descrito em `_tools/resalvas-intel-amd.md` §8 ("congela 4-5 s
depois de arrancar" quando o EHCI/OHCI tomam as portas ao BIOS): a diferença é
que aqui a espera era de 300 s em vez de bloquear logo.

Correção (esta ronda, `girotron_desktop.c`): o framebuffer passou a ser o único
dispositivo essencial e a entrada passou a ser reaberta em ciclo. O texto do
registo mudou para deixar a causa explícita:

```
GiroTron Desktop: open /dev/kbdmux falhou (errno 6: Device not configured);
    a interface abre na mesma, sem teclado
GiroTron Desktop: entrada ausente: /dev/kbdmux indisponivel (errno 6: ...);
    interface a arrancar sem entrada; volta a tentar no ciclo
GiroTron Desktop: interface a arrancar com framebuffer pronto;
    entrada teclado=indisponivel rato=indisponivel (importante, nunca bloqueante)
GiroTron Desktop: entrada: /dev/kbdmux abriu mais tarde (fd 3);
    teclado de volta sem reiniciar
```

## 5. Como validar uma imagem contra este princípio

1. Arrancar com o teclado e o rato **desligados** (ou com um menu que force o
   `usbd` a tomar as portas). A interface tem de aparecer e o registo tem de
   mostrar `interface a arrancar com framebuffer pronto`.
2. Ligar o teclado/rato já com o desktop a correr: em ≤ 5 s aparece
   `entrada: /dev/kbdmux abriu mais tarde ... teclado de volta sem reiniciar`,
   sem reinício e sem perder o que estava no ecrã.
3. No `sonda.txt`, a linha `Rato: /dev/mousemux ... eventos=N` continua a ser a
   prova do rato. `eventos=0` com o ficheiro aberto é **rato sem eventos** (a
   corrigir), não é "rato em falta" (que agora é degradação, não bloqueio).

## 6. O que este documento não decide

* **Não** autoriza tomar o EHCI/OHCI ao BIOS num arranque de produção: isso é
  uma regressão medida (`_tools/resalvas-intel-amd.md` §8) e continua proibido
  fora do modo forçado do menu.
* **Não** dispensa a entrada: se o rato não der eventos com o ficheiro aberto,
  isso é um defeito a corrigir, com a prioridade que a navegação exige.

## 7. Ver e gerir os drivers a partir da interface (CTRL+ALT+U)

O princípio tem uma consequência prática: se a entrada vem de três caminhos
possíveis (`pckbd`/PS2 por emulação do BIOS, USB HID pelo `usb_hid`, e o mux do
servidor de input), o utilizador tem de poder **ver** qual deles está vivo e
**agir** sem reiniciar. É isso que a modal de drivers faz
(`girotron_desktop.c`, `draw_drivers_modal()`).

| Ação | O que faz | O que não faz |
|---|---|---|
| `RELER` | volta a ler `/var/run/girotron-*.status`, o `girotron-hdc.log` e o `devmand-debug.log` | não escreve no disco nem reinicia serviços |
| `ENTRADA` | fecha e reabre `/dev/kbdmux` e `/dev/mousemux` (o mesmo caminho de `try_reopen_input_devices()`) | não fecha a interface, não perde janelas |
| `FECHAR` (`ESC`/`F10`) | sai da modal | — |

O que a modal mostra, e porque é o que interessa:

* o **HCD ativo** (última linha `active host controller` do `girotron-hdc.log`):
  é ele que diz se o USB está no `xhci`, `ehci` ou `ohci`;
* o estado dos serviços (`USB`, `PCI`, `ENTRADA`, `PCKBD`, `HDC`) exatamente como
  o `sonda.txt` os lê;
* os nós de dispositivos (`/dev/kbdmux`, `/dev/mousemux`, `/dev/usb_keyboard0`,
  `/dev/usb_mouse0`, `/dev/usb_disk0`, `/dev/usb_disk2`) e o pedido USB;
* um aviso explícito: **se o HCD ativo for `ehci`/`ohci`, o BIOS deixa de emular
  o PS/2** — se o `kbdmux`/`mousemux` ficarem ausentes, é para isso que serve
  `ENTRADA` e um teclado USB (ver `_tools/resalvas-intel-amd.md`, §8).

## 8. O teclado ABNT2 e o driver USB universal

Duas peças para o teclado/rato deixarem de depender da emulação PS/2 do BIOS:

1. **Mapa ABNT2 no desktop** (`key_to_char()`, `abnt2_base_char()`,
   `abnt2_compose()`): as sete teclas que o ABNT2 desloca em relação ao US
   (`´ ``, `[ {`, `] }`, `ç Ç`, `~ ^`, `' "`, `\ |`) passam a escrever o que está
   impresso na tecla, com Shift, Caps Lock e AltGr, e com **acentos mortos**
   (agudo, crase, til, circunflexo, trema).
2. **Glifos acentuados** (`render_glyph()`): a fonte é 5x7 e só tinha ASCII. Em
   vez de a redesenhar, cada letra acentuada é composta a partir do glifo base
   (a linha 0-1 das minúsculas estava livre; o `c` sobe uma linha para abrir
   espaço à cedilha). A codificação é **Latin-1**, portanto continua a ser um
   byte por caractere e nada muda nos buffers de texto.
3. **`usb_hid` universal** (`usb_hid.c`, `usb_hid.cfg`): o driver aceita HID
   com subclasse 0/protocolo 0 e descobre se é teclado ou rato pelo **HID
   report descriptor** (`usb_hid_report_kind()`), o `SET_PROTOCOL` passou a ser
   opcional e um relatório do protocolo de relatório maior do que o de boot é
   truncado em vez de matar o driver.

Limitação assumida: as **maiúsculas acentuadas** (Á, É, ...) saem sem acento,
porque o corpo delas já ocupa as 7 linhas da fonte. Escrever em maiúsculas
acentuadas num campo de texto não é (ainda) possível sem uma fonte maior.

## 10. Portas, controladores e o que cada um serve (HP AMD FCH, 2026-11-28)

O teste real na `mm25` com o teclado e o rato ligados **nas portas azuis** e o
menu 4 (EHCI) mostrou `HCD ativo: ehci  portas/disp: 5/0` e o `usbd` com
`urb stats submits=0`: **o EHCI não tinha um único dispositivo nas suas cinco
portas**. Não era o driver (`usb_hid` nem chegou a ser lançado, por um `.cfg`
inválido — ver §11), era o **sítio onde os dispositivos estavam ligados**.

Este portátil tem um chipset AMD (ids `1022:7807/7808/7809/7814`) com **três**
famílias de controladores, e cada porta física pertence a **um** deles:

| Porta física | Controlador | Velocidade | O que lá funciona | Menu |
|---|---|---|---|---|
| Azul (USB 3.0) | **xHCI** `1022:7814` (0.16.0/0.16.1) | SuperSpeed/HS | pendrive USB 3.0, extensões USB 3.0 | `5 - USB forcado xHCI` |
| Preta (USB 2.0) high-speed | **EHCI** `1022:7808` (0.18.2, 5 portas) | 480 Mbit/s | pendrive USB 2.0, hubs | `4 - USB forcado EHCI` |
| Preta (USB 2.0) low/full-speed | **OHCI** `1022:7807/7809` | 1,5/12 Mbit/s | **teclado e rato USB comuns** | `3 - USB forcado OHCI` |

Duas consequências que explicam tudo o que se viu:

1. **Um dispositivo só existe para o controlador dono da porta.** Ligar o
   teclado nas portas azuis e escolher o EHCI no menu é o mesmo que não o ligar:
   o EHCI reporta `ccs=0` (sem dispositivo) em todas as portas e o `usbd`, sem
   nada para enumerar, nunca submete um URB (`submits=0`) e nenhum nó
   `/dev/usb_keyboard*` nasce.
2. **O `usbd` ativava um controlador por arranque** até 2026-11-28 (ronda `pp`):
   hoje tem uma **máscara** (`usbd_active_mask`) e aceita listas
   (`girotron_usb_controller=ehci+ohci`); além disso, quando o EHCI sobe,
   inicia o **OHCI companheiro** e mantém-no se ele vir dispositivos — é assim
   que o teclado/rato (OHCI) e o pendrive high-speed (EHCI) passam a conviver
   no mesmo arranque apenas quando `girotron_usb_legacy=1` está ativo. No
   `auto`, só o xHCI é inicializado; EHCI/UHCI/OHCI ficam com o BIOS porque
   tomá-los pode matar a emulação PS/2 e congelar a interface. A modal de
   drivers mostra `portas/disp: 5/0` exatamente para se ver se o controlador
   tem dispositivos, em vez de se culpar o driver.

Nota sobre o handoff: quando o EHCI é tomado, o `EHCI: legacy handoff completed
in 0 ms` desliga a emulação PS/2 do BIOS (é o que mata o teclado PS/2 5-6 s
depois de arrancar, §8 do `_tools/resalvas-intel-amd.md`). Por isso o default da
imagem é `1 - GiroTron` (auto), e não o EHCI.

## 11. Regra dos ficheiros `.cfg` do devmand: sem comentários

O lexer do devmand (`minix/commands/devmand/usb_scan.l`) **não tem regra de
comentário**. O `#` é apenas "ignorado caracter a caracter" pela regra `.`, mas
as palavras-chave do ficheiro (`usb_driver`, `id`, `char`, `block`, `binary`,
`devprefix`, `bInterface*`, `upscript`, `downscript`) casam em **qualquer**
posição — inclusive dentro de texto de comentário. O resultado:

* um comentário com a palavra `id` (por exemplo dentro de "usb_**id**")
  produz um token fora de contexto → `parsing error: syntax error`;
* com erro de sintaxe, o devmand **rejeita o ficheiro todo**, pelo que **todos**
  os drivers lá declarados deixam de existir (nem o `usb_keyboard`, nem o
  `usb_mouse`, nem as entradas genéricas).

Foi exatamente isto que aconteceu na `mm25`: três comentários com "usb_hid"
deram os três `parsing error` que a sonda mostra e a modal reportava "keyboard
ausente / mouse ausente" **com razão** — o devmand nunca registou o driver.
Regra: **`.cfg` do devmand sem comentários** (a explicação fica no código e
nestes documentos). A modal de drivers conta agora esses erros e mostra
`ALERTA: N erro(s) de sintaxe nos .cfg (driver USB nao registado)`.

## 12. Dois controladores no mesmo arranque e a raiz comprimida

Até à ronda `pp` o `usbd` escolhia **um** controlador. Isso batia de frente com
a tabela do §10: um pendrive high-speed precisa do **EHCI** e um teclado/rato
comum precisa do **OHCI** — e nenhum dos dois serve o outro. O resultado no HP
era "pendrive no EHCI e teclado/rato ausentes" (ou o contrário).

O que mudou em `minix/drivers/usb/usbd/base/i386/usbd_i386.c`:

* `usbd_active_controller` (um índice) deu lugar a `usbd_active_mask` (um bit
  por controlador). Era o único sítio do usbd que usava o índice, por isso a
  mudança fica contida neste ficheiro; `usbd_deinit_hcd()` percorre a máscara.
* `usbd_requested_mask()` lê `girotron_usb_controller` e aceita **listas com
  `+`**: `ehci+ohci`, `ohci+uhci`, etc. (`off`/`none` continuam a desligar tudo).
* `usbd_start_controller(index, suffix)` faz "inicializar + ver se tem
  dispositivos + marcar o bit".
* `usbd_start_ehci_companion()`: com o **EHCI** forçado (menu 4), inicia também
  o **OHCI** e mantém-no **só se ele vir dispositivos**. É o "USB 2.0 completo":
  pendrive high-speed no EHCI, teclado/rato full/low-speed no OHCI.

Nota de risco, dita por inteiro: dois HCDs partilham o `hcd.c` e o escalonador
de URBs. O `hcd.c` trabalha por `hcd_device_state` (não há "controlador atual"
global), mas a coexistência **só se prova em hardware**; o arranque de teste é
o menu 4 com o pendrive **e** o teclado em portas pretas.

A raiz voltou a ser comprimida (ronda `pp`): `Build-GiroTron-RAMRoot-Image.sh`
usa `GIROTRON_IMGRD_COMPRESSED=1` por omissão (`zlib.compressobj(level=1)`,
`IMGRD_COMPRESSED=yes` no serviço de memória). A `mm26` foi construída com `=0`
e saiu com 521 MB; a `mm27` tem raiz de **84,3 MB** (de 335 MB) e imagem de
**177 MB**. Efeito colateral útil de diagnóstico: com a raiz comprimida, `grep`
de marcadores directamente na imagem deixa de encontrar nada — as verificações
passam a ser feitas no `destdir` (`/root/obj.i386/destdir.i386`) ou no
`boot.log`.

### 12.1 Onde se vê o rato (ronda `qq`)

O `usb_hid` é um servidor que se anuncia ao serviço `input`
(`inputdriver_announce(INPUT_DEV_MOUSE)`) e a partir daí injeta eventos no
`mousemux` que o desktop lê. Não cria `/dev/usb_mouse0`: se o rato não aparece,
a pergunta é "o `usb_hid` chegou a correr e a anunciar-se?".

Essa resposta estava a perder-se: o traço do `usb_hid` ia para `/dev/tty00`, que
nesta máquina responde `errno 5 (EIO)`. Agora escreve em
**`/var/run/girotron-usb-hid.log`** (o `tty00` fica como eco) e o `rc` resume no
`boot.log`:

```
GiroTron: usb_hid log linhas=N teclado=N rato=N configurados=N
```

As linhas decisivas desse ficheiro:

| Linha | Significa |
|---|---|
| `announcing input device as mouse` | o HID foi reconhecido como rato |
| `input server did not configure this driver` | o serviço `input` recusou-o (o rato não aparece mesmo com o USB enumerado) |
| `input server configured` | o `input` aceitou; a partir daqui os eventos vão para o `mousemux` |

E um controlador **forçado** nunca pode fazer o `usbd` falhar por não ver
dispositivos: sem `usbd` não há URBs nem enumeração nenhuma. O modo forçado fica
vivo com 0 dispositivos e escreve
`forced and active with no device yet; it stays up so a device plugged later is
enumerated`. Só o modo `auto` e o companheiro OHCI exigem dispositivos, porque aí
há alternativas para escolher.

## 9. Nota de ligação ao ramo do USB

O **EHCI é o ramo que faz transferências e dá disco USB dos dois lados**
(ronda `mm` do `CONTINUAR-PROJETO.md`, imagem `mm7`:
`EHCI ports/devices 6/1` + `EHCI: done actual/token 18/...` +
`New USB disk at /dev/usb_disk2`; a sonda `mm23-xhci` mostra o xHCI a aceitar o
contexto e a nunca gerar um evento de transferência). No HP o pendrive está numa
porta USB 2.0, portanto é o EHCI — não o xHCI — que pode trazer o disco.

## 13. As teclas de navegação nunca são impedidas (2026-12-01)

Regra de produto, com a mesma autoridade das secções anteriores e da §1 R3 do
`PROCEDIMENTO-GERAL.md`:

> A interface **nunca impede as teclas de navegação**. TAB, SHIFT+TAB, setas,
> ENTER, ESC, F1–F12, tecla Windows, CTRL, ALT e ALT+TAB chegam sempre ao
> utilizador; nenhuma janela de tempo, modal ou estado de arranque as pode
> engolir, atrasar ou ignorar.

Consequências diretas:

* nenhum caminho do `handle_key()` pode terminar em `return` por causa do
  **instante** em que a tecla chegou, nem pode condicionar uma tecla de
  navegação à fase de arranque em que o desktop está;
* a proteção contra entrada automática (teclas simuladas, autorepeat, eventos
  repetidos) faz-se **na origem** — no gerador do evento — e nunca calando o
  teclado do utilizador. No carregador, essa escolha é de construção:
  `GIROTRON_KEY_SIM_MODE` = `1` injeta ENTER, `2` drena as teclas pendentes,
  `3` consome uma tecla já disponível;
* um filtro de entrada pode, no pior caso, degradar o **efeito** de uma tecla,
  nunca retirar a **possibilidade de navegar**;
* uma tecla de navegação perdida é um **defeito com o mesmo peso do ecrã
  preto**: entra em `/var/run/girotron-boot.log` e no `implementação.md` até
  estar corrigida.

### 13.1 Histórico: a janela de arranque que bloqueava o ENTER (uiN, revertida)

Na ronda `uiN` (2026-12-01) o desktop ganhou uma janela de arranque de 8 s que
ignorava ENTER para que as teclas injetadas pelo carregador não mexessem na
interface (`KEY_SIM_GUARD_SECONDS`, `key_sim_guard_until`,
`key_sim_ignored` em `girotron_desktop.c`). Foi um erro: violava esta regra,
porque uma tecla de navegação ficava condicionada ao instante do arranque.

* a janela foi **removida** e `handle_key()` volta a tratar ENTER desde o
  primeiro evento;
* o hook do carregador (`sys/arch/i386/stand/lib/exec.c`) voltou ao estado
  original — uma única chamada `girotron_key_sim(GIROTRON_KEY_SIM_MODE)`
  depois da carga dos módulos e antes do `vbe_commit()`;
* a imagem `uiN` não se usa nem se publica; a imagem de teste seguinte é a
  `uiO`, construída com o código já revertido.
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