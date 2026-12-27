# GiroTron MINIX 15b — USB, HDC e gravação crua no pendrive

Documento reconstruído depois de um corte de luz (o original ficou corrompido).
Junta o que ficou provado pelos logs em `_tools/test-results/` e o estado atual
do código/patch em `/root/minix-src` (WSL).

> **Regras e evidências: `PROCEDIMENTO-GERAL.md`.** Este ficheiro é o diário
> cronológico; o procedimento (logs em ficheiro por componente, nada
> bloqueante, registo do que deu e do que falhou) vive naquele e manda sobre
> este.

> Estado vigente: R46 permanece a base geral. Como resultado separado, a
> candidata uiW SMP de quatro CPUs passou o teste visível no QEMU em
> 2026-12-05; consulte [limites.md](./limites.md) para a imagem final, hashes,
> patches e evidências. As entradas abaixo valem somente para as imagens
> identificadas em cada relato.

## Objetivo

Arrancar o MINIX 15b num PC real (**HP EliteDesk 705 G1, BIOS de 2014, GPU
Radeon R7**) com os **quatro drivers USB** (`xhci`, `uhci`, `ohci`, `ehci`) e,
logo no boot, **usar o pendrive USB como disco de registo**: o serviço
`girotron_hdc` abre a região crua do disco USB e o log de arranque é gravado lá
(escrita crua, sem filesystem), para futuras instalações de drives e despejo de
logs de erro.

## Arquitetura em causa

- `minix/drivers/usb/usbd` — servidor USB (`usbd`): HCD comum (`hcd.c`,
  `hcd_common.c`, `hcd_schedule.c`, `hcd_ddekit.c`) + plataformas em
  `hcd/{xhci,uhci,ohci,ehci,musb}`. O HCD **não** conduz o hardware: quem o faz
  é o driver da plataforma, que responde a `setup_device`, `reset_device`,
  `setup_stage`, `in_data_stage`/`out_data_stage`, `in_status_stage`/
  `out_status_stage`, `rx_stage`/`tx_stage`, `read_data` e `check_error`.
- `devmand` (+ `/sys/events`) — casa interfaces USB com drivers e lança-os
  (`usb_storage`, `usb_hid`, ...), criando os nós (`/dev/usb_disk2`, major 65).
- `minix/servers/girotron/main.c` — serviço `girotron_hdc`: lê o MBR do disco
  USB, abre a região crua da partição HDC (`RAW_OPEN_OK`), formata
  (`FORMAT_BEGIN`/`FORMAT_COMPLETE`) e grava os registos.
- `minix/commands/girotron/girotron_desktop.c` — interface: botão
  **"HDC / FORMATAR"**, diálogo *"FORMATAR DISCO HDC?"* com
  **"ENTER confirma; ESC cancela"** → envia o IPC `GIROTRON_HDC_IPC_FORMAT_CONFIRM`.
- `minix/releasetools/girotron_x86.rc` — sequência de arranque: serviços, HDC,
  despejos de diagnóstico no `tty00` e o *worker* do log de arranque USB.

## Correções do UHCI (todas validadas no serial)

Patch `minix/patches/minix-3.3.0-uhci-control-completion.patch` (diff real;
inclui também marcos no `hcd.c`). O `uhci.c` foi reescrito no caminho de
controlo/bulk:

1. **Uma transação por chamada** (`uhci_token_transfer`): o núcleo do HCD
   re-entra por pacote e termina o *data stage* com um pacote curto. Antes, o
   driver fazia SETUP+DATA+STATUS dentro do `setup_stage` e o ciclo do
   `hcd_setup_packet` nunca terminava (`read_data` devolvia sempre 18 ≥
   `max_packet_size` 8).
2. **QH flag (bit 1) nas 1024 entradas da frame list** durante a transferência:
   sem o bit QH o controlador não executava o *schedule* (TD ficava `ACTIVE`,
   `0x11800000`) — era o primeiro bloqueio real.
3. **Porta ativa (`PE`)**: após o *reset*, espera por `PE`/`CSC` e força o
   *enable* (`0x85`) — sem isso não passava tráfego.
4. **Pacote SETUP na janela de dados** (`UHCI_DMA_DATA_OFFSET`), deixando de
   colidir com a *queue head* que vive no offset 0 (colisão que dava
   STALL/babble).
5. **Codificação nativa `bytes - 1`** no token do TD (SETUP 8→7, dados
   `chunk`→`chunk-1`, estado 0) e **ACTLEN** lido como `bytes - 1` (+1, com
   limite) — a sonda A/B provou que é esta a convenção (com 8 o SETUP levava
   STALL, com 7 passava).
6. **Bulk por pacote**: `rx_stage`/`tx_stage` movem um pacote por chamada, usam
   os *toggles* por endpoint do HCD e `read_data` devolve o pacote recebido
   (antes copiava o buffer de controlo por cima dos dados do bulk).
7. Marcos `usbd_trace` por etapa: `setup stage ok|failed`, `data in ok|failed`,
   `in/out status stage ok|failed`, `transaction timed out|failed`,
   `root port reset complete`, `port enable forced`.

## Diagnóstico e observabilidade

- `usbd_trace` escreve **diretamente em `/dev/tty00`** (patch
  `minix-3.3.0-usbd-trace-stdio.patch`), porque o `stdout` do serviço não chega
  ao serial e o `USB_MSG` está silenciado (`usb-console-trace-noop`).
- `girotron_x86.rc`: despejos de estado do `devmand`/`usbd` (pid, `log_bytes`,
  contagens de `driver matched`/`launched driver`) e amostras repetidas do
  estado dos discos USB (`USB HDC disk scan wait=30s/60s/90s ... usb_disks=N`).
- `_tools/Extract-GiroTron-RamRoot.py` — extrai o *RAM root* (zlib) do
  `mod06_memory` para confirmar sem serial o que o guest leva.
- `_tools/Run-GiroTron-QEMU-Image.py` — runner QEMU com QMP:
  `--usb-controller {xhci,uhci,ohci,ehci}`, `--usb-storage[+ -writable]`,
  `--usb-hid {both,kbd,mouse,none}`, `--display sdl`, `--shots`,
  `--ps2` (mantém o i8042 ligado), `--wait-marker`, `--sendkeys` +
  `--sendkeys-delay`. **Nota UHCI: só tem 2 portas** → usar
  `--usb-hid none --ps2` ou `--usb-hid kbd --ps2` com pendrive.
  Corrigido nesta fase: `--sendkeys-delay` (faltava no argparse e abortava a
  injeção com `AttributeError`) e o `--ps2` (sem ele o QEMU ligava PS/2 desligado
  e o teclado do host ia para o teclado USB, que o guest não ligava → rato
  funcionava e teclado não).

## Provas medidas nos logs (o que já funciona)

`_tools/test-results/girotron-15b-usb-write.serial.log` (imagem
`girotron-15b-usb-write-20261122.img`, UHCI, 11:24) — **enumeração completa e
ligação do disco**:

```
USBD-TRACE: UHCI: setup stage ok / data in ok / in status stage ok
USBD-TRACE: HCD: device descriptor complete
USBD-TRACE: HCD: SET_ADDRESS URB handled
USBD-TRACE: HCD: enumeration complete
DEVMAND-TRACE: driver usb_storage matched for /sys/./devices/USB0/intf0/
DEVMAND-TRACE: launched label=usb_disk2 major=65 devman_id=2 pid=233
DEVMAND-TRACE: service up ok label=usb_disk2 devman_id=2
GIROTRON_HDC: SERVICE_INIT endpoint=98326 device=/dev/usb_disk2
GIROTRON_HDC: MBR_READ offset=0 bytes=512 alignment=512 result=512 errno=0
GIROTRON_HDC: RAW_OPEN_OK device=/dev/usb_disk2 disk_sectors=149504
              cylinder_sectors=2048 partition_node=1 start_lba=2048 region_sectors=131072
girotron-hdc: raw region on /dev/usb_disk2 is not formatted; desktop confirmation is required
GIROTRON_HDC: FORMAT_BEGIN device=/dev/usb_disk2 start_lba=2048 region_sectors=131072
GIROTRON_HDC: FORMAT_COMPLETE device=/dev/usb_disk2 records=0
GIROTRON_HDC: RAW_FORMAT_READY
```

Ou seja: **enumerar, casar `usb_storage`, criar `/dev/usb_disk2` (major 65),
ler o MBR e abrir/formatar a região crua já funcionam** — e o SHA-256 do
ficheiro do pendrive **já mudou** entre corridas (`A996D64D…` → `7FAB2073…`),
prova de que houve escrita no pendrive.

`girotron-15b-diag2-xhci.serial.log` (xHCI, 12:53) mostra o mesmo caminho no
xHCI, com `usb_storage` casado, transferências bulk a correr e ainda
**USB HID a funcionar** (`driver usb_mouse matched`, `USB_HID-TRACE: announcing
input device as mouse`, `input server configured`) — no xHCI há teclado e rato
USB; no UHCI (2 portas) usa-se PS/2 para a interface.

## Erros em aberto e a sua origem no código

- **"disco não configurado"** (`girotron-hdc: no raw device configured`, 
  `servers/girotron/main.c:643`): o serviço arranca antes de o disco USB existir
  (ordem do `rc`), ficando sem `raw_device_path`. Só depois de o *worker* o
  reiniciar com `/dev/usb_disk2` é que o `RAW_OPEN_OK` aparece.
- **"IPC HDC (ERRO 2)"** (ENOENT): o cliente/serviço HDC responde com erro
  quando ainda não há dispositivo configurado ou o serviço acabou de arrancar.
- **Confirmação no desktop**: sem `GIROTRON_HDC_IPC_FORMAT_CONFIRM` (botão
  "HDC / FORMATAR" → diálogo → ENTER), a região crua fica "not formatted" e não
  há registos gravados (`FORMAT_COMPLETE records=0`).
- **timeout/sleep na `usb_storage`** (achado crítico anterior): verificar o
  caminho de espera do bulk (`usb_storage` ↔ usbd) — a transferência bulk no
  UHCI é síncrona por pacote (2 s de timeout em `UHCI_DATA_TIMEOUT_MS`), pelo
  que um *sleep* curto a mais no driver faz a leitura do MBR falhar.

## Imagens de teste (em `_tools/downloads/`)

| Imagem | Papel |
| --- | --- |
| `girotron-15b-usb-write-20261122.img` | **linha 15b com os 4 drivers USB + correções**: enumera, liga `usb_disk2`, HDC abre/formatá a região crua. É a base atual. |
| `girotron-15b-usb-diag-20261122.img`, `girotron-15b-usb-diag2-20261122.img` | corridas de diagnóstico (diag2 em xHCI, com USB HID a funcionar). |
| `girotron-15b-usb-bulk/raw/bootlog-*.img` | passos intermédios do bulk, região crua e log de arranque. |
| `girotron-15b-usb-stage/setsize/final2/m1-*.img` | iterações do UHCI (marcos por etapa, SET_ADDRESS, QH/porta/codificação). |

## Como correr e validar (formato pedido)

```powershell
# janela ativa, sendkeys após 6 minutos, pendrive gravável, gravação provada por SHA-256
$img   = '_tools/downloads/girotron-15b-usb-write-20261122.img'
$stick = '_tools/test-results/girotron-usb-hdc-log-stick.img'
$antes = (Get-FileHash $stick -Algorithm SHA256).Hash
python _tools\Run-GiroTron-QEMU-Image.py --image $img `
  --prefix _tools\test-results\girotron-15b-writeconfirm `
  --usb-controller uhci --usb-hid none --ps2 `
  --usb-storage $stick --usb-storage-writable `
  --display sdl --shots --sendkeys-delay 1.2 `
  --wait-marker 'GiroTron Desktop: pronto' `
  --sendkeys 'sleep:360,esc,tab,right,right,right,right,enter,sleep:6,enter,sleep:12,esc,sleep:6' `
  --max-seconds 960 --post-desktop-seconds 620
$depois = (Get-FileHash $stick -Algorithm SHA256).Hash
if ($antes -ne $depois) { '*** GRAVACAO DETETADA ***' } else { 'SEM GRAVACAO' }
Select-String _tools\test-results\girotron-15b-writeconfirm.serial.log `
  -Pattern 'GIROTRON_HDC|BOOTLOG|WRITE|FORMAT|usb_disk|RAW_|IPC|teclado'
```

Critério de conclusão: `usb_disks=1` + `RAW_OPEN_OK` + `FORMAT_COMPLETE` com
registos + `BOOTLOG: WRITE_OK`/`RAW_WRITE_OK` no serial **e** o SHA-256 do
ficheiro do pendrive a mudar (o runner também observa `RAW_OPEN_OK` e
`BOOTLOG: WRITE_OK` na sua lista de marcadores).

## Próximos passos

1. **Confirmar no desktop** (sendkeys acima): botão "HDC / FORMATAR" → diálogo
   "FORMATAR DISCO HDC?" → ENTER → IPC `FORMAT_CONFIRM` → só então há registos.
2. **Garantir a ordem**: o `girotron_hdc` tem de ser (re)iniciado **depois** do
   disco USB existir, para não ficar "no raw device configured" (evita o
   "IPC HDC (ERRO 2)").
3. **Escrever o log de arranque** na região crua e confirmar `BOOTLOG: WRITE_OK`
   + hash do pendrive diferente.
4. **USB HID no UHCI**: hoje usa-se PS/2 (2 portas UHCI); para teclado/rato USB
   no UHCI é preciso o binding do `usb_hid` (no xHCI já funciona).
5. **Validar no PC real** (HP EliteDesk 705 G1, BIOS 2014, Radeon R7): confirmar
   que o controlador detetado é o xHCI (USB 3) e que o pendrive é o `usb_disk*`
   configurado; recolher o serial via a porta do PC.
6. Manter o *work-around* do patch: o `apply_patch_file
   minix-3.3.0-uhci-control-completion.patch` está comentado (a árvore já contém
   as alterações e o `git apply --check` recusa a reaplicação) — reactivar quando
   a árvore voltar a ser limpa a partir dos patches.

## Causa raiz da falha do `usbd` (22/11/2026) — resolvida

Sintoma em QEMU **e** no HP EliteDesk: `GiroTron: USB host controller unavailable`
sem um único `USBD-TRACE` (`devmand log ... log_bytes=0`), nenhum
`/dev/usb_disk*`, e o desktop a mostrar **"IPC HDC (ERRO)"** — porque o
`girotron_hdc` arranca sem dispositivo cru configurado e todos os pedidos IPC
(`STATUS`/`RAW_STATUS`/`FORMAT_CONFIRM`) devolvem esse erro.

Causa: a falha de energia das 12:54 deixou artefactos truncados na árvore:

```
/root/minix-src/minix/drivers/usb/usbd/base/i386/usbd.o    0 bytes  (12:54)
/root/minix-src/minix/drivers/usb/usbd/base/i386/usbd      147456   (12:54)
/root/obj.i386/destdir.i386/service/usbd                   155065   (12:54)
```

O `-B` do **bmake** (NetBSD make) é o modo de compatibilidade, **não** o
"sempre refazer" do GNU make: como o `usbd.o` truncado tinha data ≥ a do
`usbd.c`, o `make` reutilizou-o e todas as imagens seguintes levaram um `usbd`
inválido. Prova: depois do build das 13:44 o `usbd.o` continuava com 0 bytes e
data 12:54 (o build nunca o recompilou).

Reparação (validada): apagar os objetos truncados e voltar a ligar — `usbd.o`
6060 bytes, `usbd` religado (158165 bytes) com `hcd_schedule.o`, `xhci.o`,
`uhci.o`, `ehci.o`, `ohci.o` e `usbd.o` todos recompilados com `-Werror` e zero
erros (os fontes estão sãos; o problema era só o artefacto).

Guardas permanentes em `Build-GiroTron-RAMRoot-Image.sh`:

- antes dos rebuilds USB: apaga `*.o`/`*.a` de 0 bytes (e `usbd`/`usb_storage`/
  `usb_hid` truncados) e remove `destdir/service/usbd|usb_storage|usb_hid`, para
  o `make`/`install` não reutilizarem um artefacto corrompido;
- no fim: falha o build se sobreviver algum `*.o` de 0 bytes.

Correção no `rc` (`minix/releasetools/girotron_x86.rc`): a confirmação do `usbd`
passou a contar `usbd|usb_disk` em `/var/run/devmand-debug.log`. O padrão antigo
(`launched driver` + `usbd`) **nunca casava** e o arranque anunciava
`USB host startup unconfirmed after 20s` mesmo com o `usbd` ativo — foi isso que
desviou o diagnóstico no PC real.

**Nunca editar os scripts de build enquanto um build corre**: o `sh` lê o ficheiro
de forma incremental e o heredoc Python que move a raiz do ISO foi cortado a
meio (`SyntaxError: unterminated string literal`), abortando a imagem.

## Validado em QEMU (imagem `girotron-15b-usbd-fix2-20261122.img`, UHCI)

Serial `_tools/test-results/girotron-15b-usbd-fix2-uhci.serial.log`:

```
USBD-TRACE: UHCI: controller found
USBD-TRACE: UHCI: I/O bitmap not granted; using SYS_DEVIO
USBD-TRACE: UHCI: root port connected
USBD-TRACE: UHCI: controller ready for transfers
USBD-TRACE: USBD_ACTIVE: HCD, devman, USB server and URB scheduler initialized
USBD-TRACE: HCD: enumeration complete
GiroTron: HDC usando armazenamento USB /dev/usb_disk2
GiroTron: iniciando girotron_hdc: ativo
GIROTRON_HDC: SERVICE_INIT endpoint=98326 device=/dev/usb_disk2
GIROTRON_HDC: MBR_READ offset=0 bytes=512 result=512 errno=0
GIROTRON_HDC: RAW_OPEN_OK device=/dev/usb_disk2 disk_sectors=149504 cylinder_sectors=2048 partition_node=1 start_lba=2048 region_sectors=131072
GIROTRON_HDC: RAW_FORMAT_READY
service up /service/girotron_hdc exit=0
GiroTron: HDC service active
## 2026-11-24 (ronda c): o xHCI escolhido estava vazio -- todos os controladores contam

Sonda de referencia: `sonda.txt` das 22:02 (maquina AMD; colado pelo utilizador).

O que o relatorio provou, linha por linha:

* `xHCI: legacy support at 0x0500 ownership 0x00010401` + `legacy handoff
  completed in 1 ms` -> o BIOS largou o controlador. O handoff **nao** era o
  problema (a leitura anterior estava errada: o bit 16 do USBLEGSUP e o *BIOS
  owned* e ficou a 0).
* `PORTSC=0x000002a0` nas 4 portas = `pp=1 ccs=0 pls=5` -> RxDetect, portas
  **vazias**. Nao havia dispositivo nenhum naquele controlador.
* `no PCI class 0x0c0320/0x0c0310/0x0c0300 controller found` -> esta maquina nao
  expoe nenhum controlador USB 2.0. E real: o ACL do `usbd`
  (`/etc/system.conf.d/usbd`) tem `pci class 0c/03/00,10,20,30`, e o
  `ddekit_pci_init()` expoe todos os dispositivos visiveis. A leitura anterior
  ("o scan so olha a funcao 0", "o teto de 32 dispositivos") nao se aplica.
* `found PCI 00:00.0` era **falso**: `bus/device/function` do ddekit sao o
  indice na tabela dele (`dev->bus = 0; dev->slot = pci_dev_count; dev->func =
  0`), nao o endereco PCI.

Causa: `xhci_pci_init()` ficava sempre com o **primeiro** xHCI. Uma APU AMD expoe
frequentemente dois (APU + chipset); o primeiro pode estar vazio, e o teclado, o
rato e o pendrive estavam no outro. O input continuava a funcionar porque o BIOS
os emula em PS/2 (`pckbd`), o que dava a impressao de USB "meio vivo".

Correcao (imagem `girotron-15b-usb-controllers-20261124d.img`):

* `usbd_i386.c`: `usbd_pci_usb_inventory()` lista **todos** os controladores USB
  visiveis antes de escolher o HCD (`USBD: USB[n] <endereco> <tipo> class ... id
  ...`, `USBD: N PCI USB controller(s) visible`).
* `xhci.c`: `xhci_pci_init_candidate(index)` + `xhci_pci_port_survey()`; o
  `xhci_pci_init()` percorre ate 4 candidatos e fica com o que tem uma porta com
  dispositivo (`xHCI: using controller N (...)`), mantendo o primeiro quando
  nenhum tem (`xHCI: no xHCI controller reports a device; keeping controller N`).
* `xhci.c`: as portas sao relidas ate 400 ms depois do arranque (o power-up nao e
  instantaneo; ler PORTSC logo apos o reset podia dar `ccs=0` com dispositivo
  ligado) e o estado sai completo: `pp/ccs/ped/pls/speed`.
* `xhci.c`/`ehci.c`/`ohci.c`/`uhci.c`: identidade com o **endereco PCI real**
  (`ddekit_pci_get_slot_name`) e `id vid:did`; o indice do ddekit fica marcado
  como tal. `xHCI[n]: caplength/doorbells/runtime/hcsparams1/hccparams1/xecp`.
* `girotron_desktop.c`: o aviso de entrada parada repete de 30 em 30 s com o
  contador de frames (`entrada sem eventos ha N s; M frames escritos no
  framebuffer`), para separar "interface travada" (frames param) de "entrada
  morta" (frames sobem, teclas nao chegam) -- o sintoma que aparece quando o
  BIOS remexe as portas USB.
* Testes: 31 em `_tools/tests/test_girotron_sonda.py` (3 novos: inventario PCI,
  escolha do xHCI por portas com dispositivo, repeticao do aviso).
  `Verify-GiroTron-Final-Image.sh` passou a exigir os marcadores novos.

Como ler a proxima sonda:

1. `USBD: N PCI USB controller(s) visible` e as linhas `USBD: USB[n]`.
2. `xHCI: candidate n is ...` de cada candidato e `xHCI: using controller n`.
3. `ccs=1` numa porta = dispositivo ligado nesse controlador. Se o controlador
   escolhido tiver tudo a `ccs=0` e existir outro, mudar o dispositivo de porta.
4. Se so houver um controlador e tudo `ccs=0` com dispositivos ligados, desligar
   "Legacy USB Support"/"XHCI Hand-off" na BIOS e repetir.

Imagem: `_tools/downloads/girotron-15b-usb-controllers-20261124d.img`
(162 529 280 bytes; Build ID `20261124-0e4b84d6`; SHA-256
`657ceeb0504f51d941ba804f3396f08f1f81de20da37ef08229df9f6a2468450`).

Validacao desta imagem: 31 testes (`_tools/tests/test_girotron_sonda.py`) OK;
`Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK` (log em
`_tools/test-results/verify-diag-20261124d.log`); QEMU
(`_tools/test-results/diagd-runtime.*`) com o desktop pronto aos 97 s, o xHCI a
enumerar teclado e rato (`xHCI root port connected` x2) e `problem_lines=[]`.
As linhas novas do inventario so aparecem no `sonda.txt` de hardware (vao para
`/var/run/girotron-hdc.log`, que o QEMU nao expoe).

## 2026-11-24 (ronda d): o pendrive nao aparecia porque o scan PCI parava no 1o controlador

Sonda de referencia: `sonda.txt` das 23:07 (mesma maquina AMD).

O inventario da ronda anterior fez o trabalho: `7 PCI USB controller(s) visible`
-- 2 xHCI `1022:7814`, 3 OHCI `1022:7807`, 2 EHCI `1022:7808` -- e, logo a
seguir, `EHCI: no PCI class 0x0c0320 controller found`. O EHCI existe (duas
vezes) e nunca era tentado; consequentemente `/dev/usb_disk*` nunca aparecia.

Causa: em `ehci_find_pci_device()`, `ohci_find_pci_device()`,
`uhci_find_pci_device()` e `xhci_find_pci_device()` o reset de
`bus/device/function` para `DDEKIT_PCI_ANY_ID` estava **depois** da chamada que
pede o dispositivo seguinte. O ddekit compara esses valores com o registo do
dispositivo seguinte e so avanca quando sao "qualquer"; com os do anterior
(indice 0), a procura devolvia NULL. O scan terminava no **primeiro**
controlador USB da tabela -- o xHCI. Antes isto nao era visivel porque a unica
mensagem era `no PCI class ... controller found`, que parecia ausencia de
hardware.

Correcao (imagem `girotron-15b-usb-disk-20261124e.img`):

* reset das coordenadas **antes** do `ddekit_pci_find_device()` nos quatro HCDs;
* `ehci/ohci/uhci/xhci_connected_devices()` e o `auto` a escolher o primeiro
  controlador **com** dispositivo (`%s reports %d port(s) with a device`),
  mantendo o primeiro que inicializa quando nenhum tem
  (`no controller reports a device; keeping %s`);
* inventario a nomear o EHCI (progif 0x20) em vez de "USB-other";
* testes: 33 (2 novos: ordem do scan e escolha do controlador com dispositivos).

## 2026-11-25 (ronda e): a enumeracao morria no primeiro GET_DESCRIPTOR (deadlock no xHCI)

Com o scan corrigido, o ensaio em QEMU (`diagf-xhci-stick`) mostrou o pendrive a
ser **visto** pelo xHCI e a enumeracao a parar imediatamente a seguir:

```
USBD-TRACE: xHCI root port connected        (teclado + pendrive)
USBD-TRACE: xHCI: device addressed and slot enabled
USBD-TRACE: HCD: requesting device descriptor
USBD-TRACE: xHCI: control setup callback
USBD-TRACE: xHCI: control transfer submitted
                                             <- nada mais, nem timeout
```

Sem `transfer timed out` o *worker* estava preso (o timeout dispara no proprio
worker). Causa: o `xhci_worker` bombeava eventos **e** fazia o scan das portas. O
evento de ligacao faz o nucleo do HCD enumerar de forma sincrona nessa thread, e
a enumeracao fica a espera da conclusao da transferencia, que so esse worker
podia entregar -> deadlock. O UHCI ja usava o padrao correcto (scan em thread
propria).

Correcao (imagem `girotron-15b-usb-disk-20261125g.img`):

* `xhci_scan_worker` (thread `xhci-port`, ciclo 200 ms) faz o scan das portas;
  `xhci_worker` fica so com eventos e timeouts; `xhci_pci_deinit` termina ambas;
* marcos da enumeracao passam a `usbd_trace` (chegam ao serial):
  `device addressed and slot enabled`, `control transfer submitted`,
  `transfer event not for the pending transfer`, `transfer timed out`;
* ordem do `auto`: **xHCI primeiro** (e o unico HCD com transferencias
  implementadas; o EHCI deste usbd ainda nao constroi a fila);
* EHCI: liga `PORTSC.PP` (port power) nas portas e avisa quando tem dispositivos
  mas nao implementa transferencias de controlo;
* testes: 35.

## 2026-11-25 (ronda g): REVERSAO para o comportamento da imagem d

A pedido do utilizador -- as imagens e..h deixaram a interface a congelar 4-5 s
depois do arranque no PC real, com qualquer `girotron_usb_controller`, e a sonda
ficou impossivel de executar -- o codigo voltou ao estado da imagem
`girotron-15b-usb-controllers-20261124d.img`:

* `usbd_i386.c`: `auto` = primeiro controlador que inicializa (EHCI -> UHCI ->
  OHCI -> xHCI), sem `*_connected_devices()` e sem procurar controladores com
  dispositivos; o **inventario PCI mantem-se** (e a sonda que se quer).
* `ehci/ohci/uhci/xhci`: `*_find_pci_device()` voltou a fazer o reset das
  coordenadas **depois** da chamada ao ddekit (o scan para no primeiro
  dispositivo da tabela -- naquela maquina, o xHCI) e foram removidas as
  funcoes de contagem de portas.
* `ehci.c`: removidos o port power (`PORTSC.PP`) e a mensagem de "sem
  transferencias".
* `xhci.c`: removidos os rastos das rondas f/h, a thread `xhci-port` e o
  despacho fora do `event_lock`; ficam o ciclo de candidatos, a sondagem das
  portas com espera e o log de capacidades da ronda d.
* `Verify-GiroTron-Final-Image.sh` e testes: voltaram aos marcadores da ronda d
  (**31 testes**).

**Causa da instabilidade** (`_tools/resalvas-intel-amd.md` §8): com o scan
corrigido e o `auto` a procurar controladores com dispositivos, o `usbd` passou a
inicializar e a **resetar as portas dos dois EHCI e dos tres OHCI** -- os mesmos
que o BIOS usa para a emulacao PS/2 do teclado e do rato que o desktop le em
`kbdmux`/`mousemux`. O input morre e o desktop fica inutilizavel. Enquanto o
EHCI/OHCI deste usbd nao implementarem transferencias (`ehci_setup_stage`:
"queue not built yet"), o `usbd` **nao os pode tomar** num arranque normal.

Imagem: `_tools/downloads/girotron-15b-usb-controllers-20261125i.img`
SHA-256 `037c4f0291704ccfc847a1f8a0ff40e02885a83a296a0a8d5d60ba92ec99472b`.

## 2026-11-25 (ronda h): o `auto` nunca toma os USB 2.0 do BIOS; diagnostico que nao bloqueia

O sonda.txt de 2026-11-25 20:08 (PC real) parou em `after usbd_init` e trazia
`Built: Nov 22 2026 14:02:18`. Essa data **nao** identifica a imagem: `Built:` e
`__DATE__ __TIME__` de `usbd.c`, e o log de build mostra que so foram
recompilados `usbd_i386.c`, `xhci.c`, `uhci.c`, `ehci.c` e `ohci.c` -- o
`usbd.o` (22 Nov) ficou como estava e a data viajou para todas as imagens
seguintes. A auditoria do RAM-root (strings em volta de `Built:`) provou que a
imagem `20261125i` traz a sequencia **nova** de tracos (`after usbd_init` ->
`before HCD initialization` -> `after HCD initialization`): o arranque que parou
em `after usbd_init` e de uma imagem anterior a esta.

Duas regras novas, para a interface nao poder voltar a congelar:

* `usbd_i386.c`: o **`auto` so escolhe o xHCI**. EHCI/UHCI/OHCI ficam marcados
  `bios_owned` e sao ignorados (com aviso no painel) porque transportam a
  emulacao PS/2 do teclado e do rato que o desktop le. Continuam forcaveis pelo
  menu 3/4/5 ou com `girotron_usb_legacy=1`; nesse caso o usbd avisa no serial e
  no painel que o input pode morrer. Com o `auto` limitado ao xHCI, nenhuma
  versao da imagem pode voltar a tomar as portas do BIOS -- o congelamento deixa
  de ser possivel, e nao apenas "nao observado".
* `usbd.c`: o ficheiro de diagnostico e `/dev/tty00` sao abertos **uma vez** (o
  terminal com `O_NONBLOCK`) e a falha fica memorizada. Antes, cada mensagem
  fazia `open/write/close` no serial -- lento, e no PC real o `open` de um
  terminal morto (o sonda mostra `errno 5: Input/output error`) pode bloquear.
  Um usbd bloqueado a escrever no terminal e um usbd que nunca enumera.

Visibilidade dos erros, para nao depender de correr a sonda:

* `xhci.c` passou a mandar para o terminal (`usbd_trace`: serial **e** painel) o
  codigo de conclusao das transferencias de controlo/bulk, o `type/code` dos
  comandos (enable/address/configure), o slot/porta e o comprimento de cada
  submissao de controlo, e o `transfer timeout, sem evento de conclusao` do
  worker. Era exactamente isto que faltava para saber, sem sonda, onde a
  enumeracao para.

Imagem: `_tools/downloads/girotron-15b-usb-controllers-20261125j.img`
SHA-256 `213aef4ef7dac37d4bb6144fcdc953273a4c550b3ad5d32603e6136e7cd1a3e5`
(31 testes; verificacao em `_tools/test-results/verify-diag-20261125j.log`).

## 2026-11-25 (ronda f, historico): estado exacto da enumeracao xHCI (imagem h)

Ensaio `_tools/test-results/diagh-xhci-stick.*` (QEMU, xHCI + pendrive HDC). O
serial mostra, por esta ordem:

```
xHCI event worker started          <- o bombeamento de eventos corre
xHCI: command event seen   (x2)    <- Enable Slot + Address Device
xHCI: device addressed and slot enabled
HCD: requesting device descriptor
xHCI: control setup callback
xHCI: control transfer submitted
                                   <- e mais nada: nem "transfer event seen",
                                      nem "transfer timed out"
```

Leitura: o bombeamento correu (entregou os eventos de comando) e a transferencia
de controlo **foi submetida**, mas depois disso nao ha nem evento de transferencia
nem o aviso de timeout (que e produzido pelo proprio worker). Ou seja: o worker
deixa de progredir logo apos o submit, e o controlador nao entrega o evento do
GET_DESCRIPTOR.

O que ja esta corrigido e nao deve ser reaberto:

* o scan PCI percorre a tabela toda (7 controladores na maquina AMD);
* `auto` escolhe o controlador com dispositivos, xHCI primeiro;
* EHCI liga `PORTSC.PP` e avisa que nao implementa transferencias;
* scan das portas do xHCI em thread propria (`xhci-port`);
* eventos despachados fora do `event_lock`.

Proximo passo (por esta ordem, com a sonda/serial):

1. Confirmar se o worker continua vivo depois do submit: acrescentar um
   `usbd_trace` periodico (5 s) no laco do `xhci_worker` e um contador de
   iteracoes. Se o rasto aparecer, o worker vive e o controlador e que nao gera o
   evento; se nao aparecer, o worker ficou preso (procurar quem tem o
   `event_lock`).
2. Comparar `xhci_submit_control`/`xhci_enable_device` com a versao de
   2026-11-18 (a que produzia `xHCI: control transfer event completed`):
   `_tools/test-results/girotron-15b-usb-hdc-final-20261118-qemu.serial.log`
   mostra a sequencia completa que funcionava.
3. Verificar o EP0 context (MPS por speed ID, TR Dequeue Pointer | DCS) e o TRB
   de Link do anel de EP0 (`XHCI_RING_USABLE` = 255) -- um anel mal formado
   explica "doorbell sem evento".
```

Falta fechar o passo da gravação confirmada no desktop (`FORMAT_CONFIRM` →
`FORMAT_COMPLETE` com registos → `BOOTLOG: WRITE_OK` e SHA-256 do pendrive a
mudar) e repetir tudo no HP.

## Se a árvore voltar a ter objetos truncados

`sh _tools/Fix-GiroTron-Usb-Build-Artifacts.sh` — apaga os artefactos de 0 bytes
e reconstrói pela ordem certa (`libddekit` core/server/client → `usbd` →
`usb_storage` → `usb_hid`). O `rm` das bibliotecas antes do `usbd` falha a
ligação (`don't know how to make .../libddekit.a`), por isso a ordem importa.



## 2026-11-24 (ronda b): estabilidade da interface e diagnostico dos HCDs

Imagem: `_tools/downloads/girotron-15b-sonda-diag-20261124c.img`
SHA-256: `d9083335d89eeb14570a460b0d4adc618ca08892311fc08261db426f94246548`

* A sonda passou a correr num **processo filho**: `console_probe` faz `fork()`,
  `sonda_run_report` escreve a 1a e a 2a amostra no clipboard e
  `sonda_child_poll` recolhe o relatorio com `waitpid(..., WNOHANG)` no ciclo.
  Antes corria na thread da interface e cada relatorio -- com
  `open()`/`DIOCFLUSH`/montagens de volumes -- congelava o ecra durante segundos
  no HP EliteDesk 705 G1 (a queixa de 24-11-2026 20:46).
* Os diagnosticos do EHCI/OHCI/UHCI passaram de `printf()` para `USB_MSG()`:
  so o `USB_MSG` chega a `/var/run/girotron-hdc.log`, que e o que a sonda e o
  painel mostram. O proximo `sonda.txt` diz se cada controlador USB 2.0 existe
  (`no PCI class 0x0c0320 controller found`) e onde parou.
* A referencia do build tem de ser a **base MINIX 0x81** (109 MB):
  `_tools/test-results/girotron-15b-restauracao-base-20261118.img`. Uma imagem
  de produto (185 MB) ja tem as particoes 0xDA/0xDB e
  `_tools/replace_girotron_ramroot.py` recusa-a ("reference image must contain
  only the MINIX 0x81 partition") -- foi isso que abortou a primeira tentativa
  desta ronda, e nao um defeito do codigo.
* Validacao: `py -3 _tools/tests/test_girotron_sonda.py` = **28 testes OK**;
  `Verify-GiroTron-Final-Image.sh` = **VERIFICACAO: OK** (inclui os marcadores
  novos dos tres HCDs e da sonda em segundo plano); corrida QEMU
  (`_tools/test-results/diagc-runtime.*`) com o desktop vivo 97 s, sem teclas, e
  o relogio da barra a mudar entre as duas capturas.
* Por resolver: o "ecra que so aparece ao teclar" (o desktop desenha e o
  `primeiro frame` sai; o que falta e o video mostrar o framebuffer) e a
  enumeracao USB real (o relatorio seguinte diz se o EHCI/OHCI/UHCI existem
  nesta maquina ou se o unico caminho e o xHCI).

## 2026-11-26 (rondas l-m-n): o worker de eventos do xHCI nunca acorda

Estado a entrada: imagem `k` (`girotron-15b-usb-controllers-20261125k.img`,
SHA-256 `38936de548e23d45dfb1c7577d3c1db527092e5b524b3b3e040d1309387f025f`)
parava em `xHCI: control submit address/length 0, 18`, sem evento de
transferencia e **sem** `transfer timeout` no serial. A hipotese era que as
escritas do `usbd` para `/dev/tty00` se perdiam com `O_NONBLOCK`.

### Ronda l: abrir o terminal por mensagem (hipotese testada e refutada)

`minix/drivers/usb/usbd/base/usbd.c`: `usbd_trace` voltou ao esquema provado --
abre `/dev/tty00` (sem `O_NONBLOCK`), escreve e fecha em cada mensagem; ficam
apenas a memoria de falha (`tty_dead`: um terminal morto e tentado uma vez) e o
descritor do ficheiro de diagnostico em cache. O
`_tools/Build-GiroTron-15b-UsbDrivers-Image.sh` sincronizou-o para
`/root/minix-src` (`Synced into the MINIX tree: .../base/usbd.c`).

Imagem: `_tools/downloads/girotron-15b-usb-controllers-20261125l.img`
SHA-256 `9e2bb64cd6117d20f7c1b54166054d0b56907755348531971b83ca6f6db193df`
(Build ID `20261126-0e4b84d6`; 31 testes OK; `VERIFICACAO: OK`).

Ensaio QEMU `_tools/test-results/diagl-runtime.*` (xHCI + teclado/rato): o
serial **continua a parar** em `control submit address/length 0, 18`, sem
`transfer timeout`. Conclusao: as escritas nao se estavam a perder; o timeout
nunca era produzido. A hipotese do `O_NONBLOCK` fica refutada.

### Ronda m: batimento do `xhci_worker` (prova de que nao tica)

`xhci.c`: no ciclo do `xhci_worker` passou a sair, a cada 200 iteracoes (~1 s),
`xHCI: worker alive loops N active A ticks T`.
Imagem `girotron-15b-usb-controllers-20261125m.img`, SHA-256
`84a55178f2729b58af9c19447d6daa79a980dff8f7a6bf7977fbd85490622568`.

Ensaio `_tools/test-results/diagm-runtime.*`: **nenhum** `worker alive` no
serial (104-112 s de ensaio, ~31 s depois do desktop). O worker nao completa
200 iteracoes -- logo `transfer_ticks` (que precisa de 500 para o timeout)
nunca avanca.

### Ronda n: entrada e antes/depois do `msleep` (causa localizada)

`xhci.c`: mais rastos -- `xHCI: event worker started`, os 3 primeiros
`worker alive`, e `worker sleep`/`worker woke` a volta do
`ddekit_thread_msleep(5)`.
Imagem `girotron-15b-usb-controllers-20261125n.img`, SHA-256
`9c113276c0db42bdc3b71939ba4af17a98bcaf6dca1b7cbccec4d6d440d5483a`.

Ensaio `_tools/test-results/diagn-runtime.*` (serial
`_tools/test-results/diagn-runtime.serial.log`):

```
USBD-TRACE: xHCI: event worker started
USBD-TRACE: xHCI: worker alive loops 1 active 0 ticks 0
USBD-TRACE: xHCI: worker sleep
... (portas conectadas) ...
USBD-TRACE: xHCI: worker woke
USBD-TRACE: xHCI: worker alive loops 2 active 0 ticks 0
USBD-TRACE: xHCI: worker sleep
USBD-TRACE: HCD: requesting device descriptor
USBD-TRACE: xHCI: control setup callback
USBD-TRACE: xHCI: control submit slot/port 1, 1
USBD-TRACE: xHCI: control submit address/length 0, 18
GiroTron: scanning USB disks for HDC partition
(fim; nao ha segundo "worker woke")
```

O worker acorda uma vez e, na 2.a iteracao, entra no `ddekit_thread_msleep(5)`
**e nunca mais acorda**. E exatamente quando a `hcd_device_thread` (prioridade
2) comeca a enumerar e fica a espera da transferencia de controlo.

### Causa raiz

`ddekit_thread_msleep()` (libddekit `thread.c`) nao e um `nanosleep` do
sistema: poe a thread numa `sleep_queue` e depende de
`_ddekit_thread_wakeup_sleeping()` para a voltar a enfileirar. Essa funcao e
chamada **apenas pela `dispatcher_thread`** (`dde.c`), depois de um
`sef_receive_status()` devolver uma mensagem (tipicamente a notificacao CLOCK).
A `dispatcher_thread` corre a prioridade 0 e o proprio comentario avisa:
"this thread runs only when no other ddekit [thread] is ready".

Enquanto a enumeracao corre, a `hcd_device_thread` (prioridade 2,
`_ddekit_thread_set_myprio(2)`) bloqueia em `ddekit_sem_down(device->lock)`.
O serial prova que, a partir dai, o worker deixa de ser acordado. Resultado:
ninguem le o anel de eventos, o evento de conclusao do `GET_DESCRIPTOR` nao e
entregue e o timeout (contado pelo worker) tambem nao.

Nao e, portanto, um problema do xHCI nem do `usbd.c`: e o **mecanismo de
acordar threads do DDEKit/MINIX** que deixa de servir o worker quando outra
thread de prioridade superior entra na enumeracao. Isto explica porque o
"transfer timeout" nunca apareceu em nenhuma ronda (f, h, k) -- e a mesma
doenca desde que o worker passou a dormir com `msleep`.

### Opcoes de correcao (para a proxima ronda)

1. **Polling sincrono na thread que espera** -- e o que o `xhci_command()` ja
   faz com sucesso (as Enable Slot / Address Device / Configure Endpoint
   completam). Depois de `xhci_submit_control()`, a `xhci_setup_stage()`
   processa o anel (`xhci_process_events()`) com `getticks()` ate a
   transferencia terminar ou o prazo acabar, e deixa o evento pendente
   (`hcd_device_continue`) para o `hcd_device_wait()` seguinte nao bloquear.
   Nao depende de acordar o worker. Risco: um *busy* de ate 2 s a prioridade 2
   pode esfomear o desktop -- medir no QEMU com o relogio da barra a andar.
2. **Nao dormir no worker**: trocar `ddekit_thread_msleep(5)` por um
   `ddekit_sem_down` num semaforo que o handler de interrupcao/evento desperta
   (sem temporizador). Requer um semaforo por controlador.
3. **Corrigir o acordar de threads no libddekit** (`dispatcher_thread` /
   `_ddekit_thread_wakeup_sleeping`): e a correcao de raiz, mas mexe no DDEKit
   partilhado.

Recomendacao: comecar pela opcao 1 (provada no `xhci_command()` e no UHCI) e
medir no QEMU se o desktop continua a desenhar. Os rastos das rondas m/n
ficam no `xhci.c` de proposito: sao eles que confirmam a correcao (`worker
alive` passa a aparecer e `transfer timeout` passa a sair quando o evento nao
chega).

### Ronda o/p: as duas correcoes que destravaram a enumeracao

O passo 1 do plano (processar o anel na thread que espera) foi implementado no
`xhci.c` e, com ele, apareceu um segundo bloqueio no scheduler de URBs.

**Correcao 1 -- transferencia sincrona no xHCI (`xhci.c`).**
`xhci_wait_transfer()` processa o anel de eventos (`xhci_process_events()`) na
propria thread que submeteu a transferencia, com `getticks()` e o prazo de
`XHCI_TIMEOUT_MS` (2 s), e despacha a conclusao fora do `event_lock`; o
`hcd_device_continue()` deixa o evento de endpoint pendente para o
`hcd_device_wait()` seguinte. E chamada no fim de `xhci_submit_control()` e de
`xhci_submit_bulk()`.

Imagem `...20261125o.img` (SHA-256
`17874441844ee8ad5b2609701058ed543701770ab3da4a8abad03e3eb80084dc`), ensaio
`_tools/test-results/diago-runtime.*`:

```
xHCI: control submit address/length 0, 18
xHCI: control completion code/actual (1=OK, 13=short) 1, 18   <- GET_DESCRIPTOR COMPLETA
HCD: control endpoint event received
HCD: device descriptor complete
HCD: setting device address
(fim -- o SET_ADDRESS fica preso)
```

O primeiro bloqueio caiu; o `SET_ADDRESS` parou logo a seguir, e a causa era
outra.

**Correcao 2 -- o scheduler de URBs morria no `down_timed` (`hcd_schedule.c`).**
`hcd_urb_scheduler_task()` esperava a conclusao com
`ddekit_sem_down_timed(handled_lock, HCD_URB_TIMEOUT_MS)`, mas
`ddekit_sem_down_timed()` **nao esta implementado** no libddekit deste port
(`semaphore.c`: `ddekit_panic("not implemented!")`). O scheduler entregava o
primeiro URB (o `GET_DESCRIPTOR`) e morria logo a seguir; o `SET_ADDRESS`
seguinte nunca era entregue -- exactamente o silencio observado. Passou a usar
`ddekit_sem_down(handled_lock)`; `hcd_complete_urb()` chama
`hcd_urb_handled()` mesmo no caminho de desconexao (`hcd.c:460`), por isso a
espera simples nao fica pendurada em operacao normal.

Imagem `...20261125p.img` (SHA-256
`b1d2ea4fe21ba0ecf9edb24ad78803a33022edc16b147c0e0f70c62063524f71`).

**Resultado em QEMU** (`_tools/test-results/diagp-runtime.*`: xHCI + teclado +
rato; `problem_lines=[]`, desktop aos 73 s):

```
HCD: device descriptor complete
HCD: setting device address
HCD: SET_ADDRESS URB event received
xHCI: address-device command completed
HCD: SET_ADDRESS URB handled
HCD: device address set
HCD: requesting configuration descriptors
...
xHCI: device configured, VID/PID 1575, 1
HCD: enumeration complete
USBD-DISPATCH: device connect id=0 interfaces=0x1 result=0
DEVMAND-TRACE: driver usb_keyboard matched
DEVMAND-TRACE: launched label=usb_keyboard2 major=65 devman_id=2 pid=295
```

Com o pendrive de teste (`--usb-storage girotron-usb-hdc-log-stick.img`,
`_tools/test-results/diagps-runtime.*`):

```
xHCI: device configured, VID/PID 18164, 1
HCD: enumeration complete
DEVMAND-TRACE: driver usb_storage matched
DEVMAND-TRACE: launched label=usb_disk2 major=65 devman_id=2 pid=295
```

`pendrive_markers={"usb_disk": 146}` e
`usb_scan_lines=["launched label=usb_disk2 major=65 ..."]`: o `usb_storage`
foi lancado e o no `/dev/usb_disk2` existe. O desktop manteve-se vivo e
`problem_lines=[]` -- o polling sincrono nao esfomeou a interface.

O `usbd` continua a ter o worker de eventos adormecido ("worker sleep" sem
"worker woke"), mas ja nao e ele que faz a enumeracao andar: as transferencias
sao processadas na thread que espera, como no `xhci_command()`/UHCI. O worker
serve agora de segunda via; o `ddekit_thread_msleep()` continua a ser um
problema em aberto no libddekit (ver causa raiz acima).

### Ronda p (limite): a leitura do disco USB ainda expira

Com o pendrive ligado e um ensaio mais longo (90 s depois do desktop,
`_tools/test-results/diagps2-runtime.*`), o arranque fecha mais um passo:

```
GiroTron: USB host startup confirmed after 4s (drivers lancados=1)
devmand log: New USB disk at /dev/usb_disk2.
GiroTron: allowing USB storage 10 seconds to settle
GiroTron: boot-log worker started; scanning /dev/usb_disk* (20 tentativas, 90 s por sonda)
GiroTron: command timed out after 15s: /usr/bin/dd if=/dev/usb_disk2 ... bs=512 count=1
```

Ou seja: enumeracao, `usb_storage`, o no `/dev/usb_disk2` e o varrimento do
worker do log de arranque ja funcionam; falta a **transferencia bulk**. O `dd`
de 512 bytes expira aos 15 s (o prazo do `run_with_timeout` do rc), portanto o
proximo bloqueio esta no caminho bulk do xHCI (`xhci_submit_bulk()` ->
`xhci_wait_transfer()`), nao na enumeracao.

Pistas para a proxima ronda:

- o `usb_storage` fala SCSI por bulk; a primeira leitura so acontece depois de
  `Read Capacity`/`Read(10)`, que agora usam o mesmo polling sincrono;
- comparar com o ensaio de 2026-11-18 (`...-xhci-polling...serial.log`, onde
  `RAW_OPEN_OK` em `/dev/usb_disk2` funcionava) para ver o que mudou nos aneis
  de bulk (DCI, `transfer_dci`, `max_packet_size`) desde entao;
- confirmar no serial se aparecem `xHCI: submit bulk IN` e/ou
  `xHCI: transfer timeout` no momento do `dd` (nesta amostra o serial ficou no
  timeout do `dd`).

### Ronda q: item 4 — CTRL+ALT+DEL e contador de teclado (codigo feito; teclado ainda bloqueado)

`minix/commands/girotron/girotron_desktop.c`:

* a barra de tarefas passa a desenhar `TECLADO:<n>` (o `keyboard_event_count`
  que ja existia, agora visivel e a subir a cada evento que chega ao desktop);
* `ctrl_down` (como o `alt_down` do ALT+TAB);
* CTRL+ALT+DEL abre um modal `REINICIAR O SISTEMA?` com contagem regressiva de
  10 s e dois botoes: **REINICIAR** (`reboot(RB_AUTOBOOT)`) e **APAGAR**
  (`reboot(RB_POWERDOWN)`); ENTER confirma, TAB troca, ESC cancela, e a
  contagem a 0 reinicia sozinha. O PM so aceita `PM_REBOOT` com
  `mp_effuid == SUPER_USER` e o desktop corre como root a partir do rc; nada e
  escrito no disco enquanto o modal esta aberto.

Imagem `...20261125q.img`, SHA-256
`3bc06fcaed001bfb769e677480461815a72cca7952a39e189461544d52ee0f69`,
**Boot ID `20261126-78628e2d`** (mudou porque o `girotron_desktop.c` entra no
digest do build). 31 testes OK; o desktop compila com `-Werror`.

Ensaio QEMU (`_tools/test-results/diagq2-runtime.*`), teclas enviadas **depois**
de `launched label=usb_keyboard` (`sleep:3,ctrl-alt-delete,sleep:2,esc`):

* o `usb_keyboard2` e lancado (slot 2) e a enumeracao completa;
* mas o serial nao tem **um unico** `xHCI: submit bulk IN` nem
  `transfer timeout`, e o desktop regista `entrada sem eventos ha 40 s`
  (`input_markers={}`).

Conclusao: o **servico `usb_hid` nao arranca** (ver Ronda r) -- por isso nao ha
URBs HID. E um bloqueio **distinto** do `dd` (bulk). A UI do item 4 esta feita e
compila, mas **nao pode ser validada ponta-a-ponta** enquanto o teclado USB nao
entregar eventos; os `diagq2-runtime.step01..05.ppm` mostram o desktop sem o
modal porque as teclas nunca la chegaram.

Regressao: arranque normal (`problem_lines=[]`, desktop vivo) e 31 testes OK.

### Ronda r: porque o `usb_hid` nao submete URBs (o servico nao arranca)

Instrumentei o `usb_hid.c` com dois rastos -- logo apos `ddekit_init()` e o
resultado de `ds_retrieve_label_name()` -- confirmados no binario da imagem `r`
(`...20261125r.img`, SHA-256
`f58dc2ccc1204095027454eac8be1f850257bc213734300dbafa5755ac600d47`, Boot ID
`20261126-637a60e8`).

Ensaio `_tools/test-results/diagr-runtime.*`:

* o devmand faz `launched label=usb_keyboard2 major=65 ... pid=N`;
* **nao aparece** `USB_HID-TRACE: after ddekit_init` nem
  `ds_retrieve_label_name result=...`;
* **nao aparece** `service up ok` nem `start failed` (o cliente `/bin/service`
  fica preso a espera que o servico fique "up");
* zero `USB_REGISTER`/`USB_ANNOUNCE` e zero `submit bulk IN`.

Logo o `usb_hid` **nao chega a ser um servico a correr**: fica no arranque, e o
`service up` espera por ele. O `usb_storage` arranca pelo **mesmo** mecanismo
dinamico do devmand (cria `/dev/usb_disk2`) e tambem chama `ddekit_init`, por
isso o `ddekit_init` funciona em geral -- a falha e especifica do `usb_hid`.

**Correcao ao diagnostico anterior:** o bloqueio do teclado (**HID**) e o do
`dd` (**bulk**) sao **dois problemas distintos**:

- HID: o servico `usb_hid` nao arranca -> zero `submit bulk IN`;
- bulk: o `usb_storage` arranca, mas a leitura `dd`/SCSI expira (a resolver no
  caminho bulk do xHCI).

Proximo passo para o HID: instrumentar o arranque **sem depender do
`/dev/tty00`** (escrever num ficheiro que o rc/sonda le, ou ligar o stderr do
servico ao serial) e comparar `usb_hid` com `usb_storage` (`main`/`conf`) para
achar a diferenca; testar tambem arrancar o `usb_hid` pelo rc no boot (label
estatico) para ver se sobe.

### Ronda s: o bulk nao chega ao xHCI -- o URB de cliente para no `usbd`

Verificacao pedida: procurar `submit bulk IN` no serial do ensaio com pendrive
(`_tools/test-results/diagps-runtime.*` e `diagps2-runtime.*`). Resultado:

* **zero** `submit bulk IN` e **zero** `control submit` **depois** da
  enumeracao -- ou seja, **nenhum URB de cliente** (do `usb_storage`/`usb_hid`)
  chega ao HCD. O `usb_storage` arranca e cria `/dev/usb_disk2`, mas o URB do
  `dd` nunca entra no xHCI. O bloqueio **nao** esta no `xhci_submit_bulk()`/
  `xhci_wait_transfer()`.
* `usb_client.c` e assincrono (so um `completion` callback) -- nao ha
  `msleep`/`sem_down` a prender o cliente.
* No `usb_server.c`, `ddekit_usb_server_init()` corre `_ddekit_usb_thread(NULL)`
  **na propria** `usbd_server_thread`: um laco
  `ddekit_minix_rcv(mq); handle_msg(&m);`. O `submit_urb()` rejeita o URB (com
  `usbd_dispatch_trace("urb rejected: driver ep=%d dev_id=%d")`) quando
  `_devices[drv->dev].dev == NULL`. No serial **nao aparece** `urb rejected`
  nem `USB_REGISTER_DRIVER` -- so `USBD-DISPATCH: device connect id=0 ... result=0`.

Leitura: o dispositivo foi ligado a um driver (`device connect result=0`), mas
os URBs que o cliente envia depois **nao chegam a ser despachados** (sem
`submit bulk`/`control submit`, sem `urb rejected`). Falta instrumentar o
`submit_urb()` do `usb_server.c` em **cada** saida (driver nao encontrado,
ENODEV, resultado do `ddekit_usb_submit_urb`) para ver onde o URB morre.

**Comparacao `usb_storage` vs `usb_hid`:** ambos chamam `ddekit_init()` e, numa
thread, `ddekit_usb_init(&driver, NULL, NULL)` (que **entra no laco do
cliente**). O `usb_storage` chega la (cria o no); o `usb_hid` **nao chega ao
primeiro trace** -- bloqueia antes, entre `ddekit_init()` e o registo.

Proximo passo (bulk): instrumentar `usb_server.c::submit_urb()` nos 3 caminhos
de saida com `usbd_dispatch_trace`, e o `usb_hid` numa linha de registo que
**nao** dependa do `/dev/tty00` (ex.: `/var/run/girotron-usbhid.log`, que o rc
despeja tal como faz com o `devmand-debug.log`). Assim se ve, no serial, onde
cada URB para.

### Ronda u: instrumentacao leve ainda para o serial; a `p` continua a ultima boa

Imagem `...20261125u.img` (SHA-256
`4307141fba44f08e43e39641ba35900b9705600336a6d7de9dd96aef696d36bf`, Boot ID
`20261126-15c207b3`): contadores leves no `usb_server.c` (uma linha no 1.o URB
e a cada 256), `usb_hid` com escritas de arranque so no `main` (2 `fopen`), e o
*dump* desse ficheiro no `rc`.

Ensaio `_tools/test-results/diagu-runtime.*` (`--usb-storage`, 120 s
pos-desktop):

* o sistema corre os 197 s, desktop vivo, `problem_lines=[]`;
* as duas enumeracoes terminam (`enumeration complete` nas linhas 122 e 184);
* mas o **serial deixa de ser capturado** em `scanning USB disks` (linha 187),
  como nas imagens `s`/`t` -- e por isso **nao aparecem** `urb stats`,
  `usb_hid log` nem `New USB disk`.

Conclusao: o sistema nao encrava (corre e nao tem `problem_lines`), mas a
**captura serial** para quando se acrescenta a instrumentacao no `usb_hid`/`rc`.
A `p` (SHA-256
`b1d2ea4fe21ba0ecf9edb24ad78803a33022edc16b147c0e0f70c62063524f71`) continua a
ser a **ultima imagem boa**. A arvore voltou ao equivalente da `p` (o
`usb_hid.c` e o `rc` foram revertidos; os contadores do `usb_server.c` ficam,
sao inocuos).

Proximo passo (bulk/HID) sem tocar na captura serial:
1. Nao usar o *dump* do `rc`; ler os contadores/ficheiro pela **sonda** (comando
   `sonda` no desktop) ou com o QEMU em `-serial telnet/stdio` em vez de
   ficheiro.
2. Instrumentar o `usb_server` para escrever os contadores **num ficheiro** que a
   sonda le (em vez de `usbd_dispatch_trace` por URB), eliminando o I/O no
   caminho quente.
3. So depois, com a captura estavel, repetir a leitura do bulk (`dd`) e do HID.

### Ronda v: contadores em ficheiro + sonda; a imagem para teste real

Imagem `...20261125v.img`, SHA-256
`ba81c335e49778c033b130a64b00addd0bbb9651103ec4acd5bc1190255e526f`, Boot ID
`20261126-a4bccd33`.

Mudancas:

* `usb_server.c` escreve os contadores em `/var/run/girotron-urbstats`
  (`submits/ok/err/enodev/unreg`), sem `usbd_dispatch_trace` por URB (nao
  compete com a captura serial); escreve no 1.o URB, a cada 256, e em cada
  rejeicao (ENODEV/nao registado);
* a **sonda** passou a ler esse ficheiro e a mostrar a linha
  **`urb stats (usbd): ...`** no inicio do relatorio;
* `usb_hid.c` e `rc` ficam **revertidos** (sem o `bootlog`/`dump` que paravam a
  captura serial).

Ensaio `_tools/test-results/diagv-runtime.*` (pendrive + teclado):

* **o serial ja passa de `scanning USB disks`** (a captura estavel voltou);
* `USB host startup confirmed after 3s (drivers lancados=1)`;
* **`New USB disk at /dev/usb_disk2.`** -- o disco USB aparece;
* `boot-log worker started; scanning /dev/usb_disk*`;
* `dd if=/dev/usb_disk2 ...` ainda **expira aos 15 s** (o bloqueio bulk
  persiste) -- agora diagnosticavel no PC real pela linha `urb stats (usbd)`
  da sonda (ENODEV = dispositivo nao ligado ao driver; unreg = endpoint nao
  registado; err = falha do `ddekit_usb_submit_urb`);
* `problem_lines=[]`.

**Esta e a imagem recomendada para teste real** (F11 da sonda -> `sonda.txt`
com os nos `/dev/usb_disk*` e a linha `urb stats`).

---

## Ronda ff (2026-11-27): a causa real do "usbd parado" no PC e o tty00 bloqueante

### O que a sonda do HP (imagem `ee`) provou

`/var/run/girotron-hdc.log` terminava em **`USBD-TRACE: before HCD
initialization`** e nada mais. Confirmei que o binario instalado (`/service/usbd`,
build 27-11 18:48:53) **contem** o rasto seguinte
(`inventory: before ddekit_pci_init`). Logo o `usbd` nao morreu nem se perdeu
uma linha no ficheiro: ficou **preso dentro do proprio `usbd_trace()`**, depois
de escrever a linha no ficheiro e ao escreve-la no **`/dev/tty00`**.

`usbd_diag_tty_write()` abria `USBD_DIAG_TTY` com `O_WRONLY` **bloqueante**.
No PC real, com VBE ativo, ninguem le o `tty00`: o buffer enche e o `write()`
espera para sempre. E a mesma licao ja documentada no `rc` ("com o VBE ativo
ninguem le /dev/console nem /dev/tty00 e a escrita enchia o buffer").

O mesmo defeito existia em `usbd_dispatch_trace()` (`usb_server.c`), que abre
`/dev/tty00` com `O_WRONLY` a cada URB/registo.

### Correcoes (verificadas no codigo, validadas no QEMU)

1. **`usbd.c` — `usbd_diag_tty_write()`**: `open(..., O_WRONLY | O_NONBLOCK)`.
   Uma falha/EAGAIN marca `tty_dead` e o terminal deixa de ser tentado. O
   ficheiro e escrito **antes** (ordem ja corrigida na ronda dd).
2. **`usb_server.c` — `usbd_dispatch_trace()`**: idem (`O_NONBLOCK` + `tty_dead`);
   deixa de poder prender o `usbd` no registo de URBs.
3. **`usb_server.c` — `urb_stats_write()` no arranque** de
   `ddekit_usb_server_init()`. Assim `/var/run/girotron-urbstats` **existe
   sempre** e a sonda distingue "o servico de URBs nao arrancou" (ficheiro
   ausente) de "arrancou e ninguem submeteu" (`submits=0`).
4. **`pci.c` — `pci_init_trace()`**: a primeira marca real abre o ficheiro em
   modo `"w"` e **apaga o marcador `service callback not reached`** que o `rc`
   deixa. Sem isto a sonda mostrava a frase para sempre.
5. **Sonda** — veredicto explicito do PCI na convencao da MINIX:
   `-> PCI: OK (0 = sucesso em MINIX)`. Recorde-se: `callback_entered=0`,
   `apic_enabled=0`, `pci_intel_init=0` e `init_complete=0` sao **todos
   sucesso** (0 = OK); o relatorio anterior lia-os como falha. A mensagem de
   `urb stats` ausente tambem foi clarificada.

### Ensaio `diagff3-runtime` (imagem `ff`, pendrive + teclado)

`problem_lines=[]`, desktop pronto, e -- o essencial -- o `usbd` **passa do
ponto onde parava no PC**:

```
USBD-TRACE: before HCD initialization
USBD-TRACE: USBD: inventory: before ddekit_pci_init
USBD-TRACE: USBD: inventory: after ddekit_pci_init
USBD-TRACE: USBD: active host controller selected
USBD-TRACE: after HCD initialization          <-- nunca chegava aqui
USBD-DISPATCH: urb stats (usbd): submits=0 ok=0 err=0 enodev=0 unreg=0
DEVMAND-TRACE: driver usb_storage matched for /sys/./devices/USB0/intf0/
DEVMAND-TRACE: launched label=usb_disk2 major=65 devman_id=2 pid=295
```

### Nota de metodo (importante para os proximos ensaios)

O `-serial file:` do QEMU **fica em buffer**: enquanto o QEMU corre o ficheiro
mostra **0 bytes** e so aparece completo quando o processo termina. Varias
leituras "sem serial" desta sessao foram apenas isso. Confirmado com os
contadores de I/O do processo (leu 45 MB do modulo RAM-root a 100% CPU) e com o
`diagff3-runtime.serial.log` a passar de 0 para **8760 bytes** no instante em
que o QEMU foi fechado. **Nunca matar o ensaio para "ver" o serial: esperar pelo
fim.**

### Imagem

`_tools/downloads/girotron-15b-usb-controllers-20261127-ff.img`,
SHA-256 `79c2cac9ff67253bde7e2ed7f5cce6165012343d08ba07b93563604438b0a0d5`,
Boot ID `20261127-87b92d2a`, 185 597 952 bytes. Estrutura verificada
(MBR `55 aa`, ISO PVD `CD001`) e comparada com a `ee`.

---

## Ronda gg (2026-11-27): imagem final, `urb stats` provado e o que falta

### O que o `urb stats` provou (imagem `ff`, ensaio `diagff5-runtime`)

```
 55: USBD-DISPATCH: urb stats (usbd): submits=0 ok=0 err=0 enodev=0 unreg=0
193: New USB disk at /dev/usb_disk2.
199: GiroTron: boot-log probe attempt=0
200: GiroTron: command timed out after 15s: /usr/bin/dd if=/dev/usb_disk2 ...
```

O `submits` ficou em **0** mesmo depois do `dd` expirar. Conclusao, agora
medida e nao suposta: **o URB do `usb_storage` nunca chega ao `submit_urb()` do
`usbd`**. Nao e ENODEV (`enodev=0`), nao e endpoint por registar (`unreg=0`),
nao e rejeicao (`err=0`): o pedido para antes de entrar no servidor de URBs.

O `usb_client.c` escreve `/var/run/girotron-urbclient` **antes** de
`usb_send_urb()` (codigo verificado), por isso a sonda distingue os dois casos:

* `urb client` com `client_submits>=1` e `urb stats submits=0` -> o pedido morre
  no `ipc_sendrec` para o `usbd` (lado do servidor/dispatcher);
* `urb client` ausente -> o `usb_storage` nem chega a pedir a transferencia
  (fica antes, no proprio driver).

### Reforcos adicionais nesta ronda

* **`usbd.c`**: o `usbd_trace()` deixou de fazer `printf()` (o stdout do servico
  pode acabar no `/dev/console` com VBE e sem leitor). Fica o ficheiro + o
  `/dev/tty00` nao bloqueante.
* **`usb_client.c`**: removido o bloco morto que ainda mencionava o `tty00`.
* **`Build-GiroTron-15b-UsbDrivers-Image.sh`**: passa a sincronizar
  `libddekit/src/{usb_server,usb_client,semaphore,dde}.c`. Sem isto, uma
  reconstrucao voltava a usar as copias antigas de `/root/minix-src` (o
  `copy_missing_tree` nunca substitui o que ja existe) e **as correcoes
  desapareciam da imagem sem aviso**.
* **`apply-girotron-minix-patches.sh`**: o marcador de "ja aplicado" de
  `minix-3.3.0-usbd-trace-stdio.patch` passou a reconhecer a forma final do
  rasto (`usbd_diag_tty_write`), porque o `printf` + `open()` bloqueante que
  esse patch introduzia foi substituido de proposito. Sem esta atualizacao o
  build abortava com "patch does not apply".

### Ensaio `diaggg-runtime` / `diaggg2-runtime` (imagem `gg`)

`problem_lines=[]`, e o `usbd` passa do ponto onde parava no PC:

```
USBD-TRACE: USBD: inventory: after ddekit_pci_init
USBD-TRACE: USBD: active host controller selected
USBD-TRACE: after HCD initialization
USBD-DISPATCH: urb stats (usbd): submits=0 ok=0 err=0 enodev=0 unreg=0
DEVMAND-TRACE: driver usb_storage matched for /sys/./devices/USB0/intf0/
DEVMAND-TRACE: launched label=usb_disk2 major=65 devman_id=2 pid=295
```

A linha `New USB disk at /dev/usb_disk2.` aparece em **alguns** ensaios (`ff4`,
`ff5`) e nao noutros (`gg`, `gg2`). Nao e regressao de codigo: essa linha e
escrita pelo `usb_storage` e so chega ao serial quando o **worker do `rc`**
desperta e despeja o `devmand-debug.log` -- e esse worker depende do
`ddekit_thread_msleep()`, que e justamente o mecanismo avariado que ainda nao
foi corrigido (o worker do xHCI, nas rondas l-m-n, mostrava o mesmo sintoma).
Ou seja: o `usb_disk2` **e lancado** em todos os ensaios (`launched
label=usb_disk2`), o que varia e o momento em que o `rc` consegue falar sobre
ele.

### Imagem final

`_tools/downloads/girotron-15b-usb-controllers-20261127-gg.img`,
SHA-256 `36f50ff84e335874b20c6bb47b2ff6846a1b4cea0b348a5ff07f7e79ed73fcba`,
Boot ID `20261127-f68b9e14`.

### Proximo passo (unico bloqueio restante)

Com o `usbd` a arrancar e a enumerar, falta **o pedido do driver chegar ao
`usbd`** (`urb stats submits` continua 0). O proximo trabalho e instrumentar o
`ipc_sendrec`/`usb_send_urb` do cliente com um contador escrito antes e depois
do envio (`client_before`/`client_after`) para provar onde fica: no
`ipc_sendrec` ou antes dele. Depois disso a correcao e a de raiz do
`ddekit_thread_msleep`/dispatcher, que resolve ao mesmo tempo o worker do xHCI,
o worker do `rc` e a entrega de URBs.

---

## Ronda hh (2026-11-27): o disco USB funciona (um dispositivo)

### A causa que faltava: o laco sincrono nao cedia o processador

`xhci_wait_transfer()` (rondas o/p) processa o anel de eventos na thread que
submeteu a transferencia. Essa thread corre a **prioridade 2**; a
`dispatcher_thread` (que recebe as mensagens do MINIX, enfileira os URBs dos
drivers e acorda as threads adormecidas) corre a **prioridade 0** e, por
desenho, "so corre quando nenhuma outra thread esta pronta".

O laco fazia:

```c
while (controller->transfer_active) {
        xhci_process_events(controller);   /* sem yield! */
        ...
}
```

Ou seja: durante os 2 s do timeout a dispatcher **nao corria**. Consequencias
medidas: nenhuma mensagem era entregue (o `usb_storage` nunca via o seu URB
respondido), e o proprio alarme (`sys_setalarm`) que faz o
`ddekit_thread_msleep` avancar tambem nao era processado -- o que explica, de
uma so vez, o worker do xHCI, o worker do `rc` e a entrega de URBs.

Correcao (uma linha, com o porque escrito no codigo):

```c
                ddekit_thread_schedule();   /* ceder a dispatcher (prio 0) */
```

Complemento de diagnostico: `usb_client.c` passou a escrever
`/var/run/girotron-urbclient` **antes e depois** de `usb_send_urb()`
(`before=N after=N errors=N`); se `before` subir e `after` nao, o pedido morre
no `ipc_sendrec`.

### Ensaio `diaghh1-runtime` (imagem `hh`, SO o pendrive, sem HID)

```
 46: USBD-TRACE: after HCD initialization
 55: USBD-DISPATCH: urb stats (usbd): submits=0 ok=0 err=0 enodev=0 unreg=0
115: USBD-TRACE: xHCI: device configured, VID/PID 18164, 1        (o pendrive)
150: USBD-DISPATCH: urb stats (usbd): submits=1 ok=1 err=0 enodev=0 unreg=0
     USBD-TRACE: usb_storage: test unit ready attempt=0x00000001
     GiroTron: USB host startup confirmed after 3s (drivers lancados=1)
     USBD-TRACE: xHCI: submit bulk OUT
     USBD-TRACE: xHCI: bulk completion code/actual (1=OK, 13=short) 1, 31   (CBW)
     USBD-TRACE: xHCI: submit bulk IN
     USBD-TRACE: xHCI: bulk completion code/actual (1=OK, 13=short) 1, 13   (CSW)
192: New USB disk at /dev/usb_disk2.
```

e nos marcadores do ensaio:

```
usb_scan_lines=["...launched label=usb_disk2...",
                "DEVMAND-TRACE: service up ok label=usb_disk2 devman_id=2",
                "New USB disk at /dev/usb_disk2."]
problem_lines=[]
```

**O caminho completo funciona**: enumeracao -> `service up ok` do driver ->
URB submetido (`submits=1 ok=1`) -> SCSI TEST UNIT READY -> CBW/CSW bulk a
completar com codigo 1 (OK) -> no de disco criado.

### O que ainda falha: dois dispositivos ao mesmo tempo

Com teclado + rato + pendrive (`diaghh-runtime`), o **primeiro** dispositivo
(teclado, VID/PID 1575) enumera e o **segundo** fica em `HCD: requesting device
descriptor`. A causa e a ja documentada no ponto 5 do plano: o estado da
transferencia e **global ao controlador** (`active_slot`, `transfer_active`,
`transfer_slot`, `transfer_dci`, `transfer_*`, `data_memory/data_physical`) e
nao por slot/porta. Dois dispositivos a enumerar colidem nesse estado.

### Imagem final

`_tools/downloads/girotron-15b-usb-controllers-20261127-hh.img`,
SHA-256 `e2c2bc0a57a03a8934ec424d52f5ad33372c2f2993d6ef48166e71782ea9e6ba`,
Boot ID `20261127-f68b9e14`.

### Proximo passo (ponto 5 do plano)

Passar o estado de transferencia a ser **por slot** (`active_slot` por porta,
buffer DMA por slot, roteamento do evento por slot/dci) para o segundo
dispositivo deixar de colidir com o primeiro. Ate la, a imagem funciona com um
dispositivo USB de cada vez -- e o disco USB e o que interessa para o HDC 0xDB.

---

## Ronda ii (2026-11-27): varios dispositivos e a espera limitada do agendador

### O que estava a bloquear o 2.o dispositivo

`hcd_schedule.c` esperava pela conclusao do URB com `ddekit_sem_down()` **sem
limite**. Uma conclusao perdida (ou um URB cuja conclusao o anel de eventos ja
nao entrega) prendia o **agendador de URBs** para sempre: o URB do dispositivo
seguinte ficava na fila e nunca era despachado. Foi exatamente o que se viu --
o 1.o dispositivo completava a enumeracao e o 2.o parava em
`HCD: requesting device descriptor` sem mais nenhum rasto.

Correcao: espera **limitada** com o `ddekit_sem_down_timed()` implementado na
ronda do ponto 2 (que agora funciona porque **cede o processador** entre
tentativas -- com o laco sem yield ele proprio travava a dispatcher):

```c
if (0 != ddekit_sem_down_timed(handled_lock, HCD_URB_TIMEOUT_MS)) {
        usbd_trace("HCD: URB watchdog expirou; URB libertado com ETIMEDOUT");
        if (current_device->urb == current_urb)
                current_device->urb = NULL;
        (void)hcd_timeout_urb(current_urb);   /* ETIMEDOUT + avisa o cliente */
}
```

Assim o agendador nunca fica preso: no pior caso liberta o URB com ETIMEDOUT e
continua para o seguinte.

### Ensaio `diagii-runtime` / `diagii2-runtime` (imagem `ii`, teclado + rato + pendrive)

Antes desta correcao (imagem `hh`) so o **primeiro** dispositivo enumerava.
Agora enumeram **todos os que interessam**:

```
 55: USBD-DISPATCH: urb stats (usbd): submits=0 ok=0 err=0 enodev=0 unreg=0
119: USBD-TRACE: xHCI: device configured, VID/PID 18164, 1     <- o pendrive
180: USBD-TRACE: xHCI: device configured, VID/PID 1575, 1      <- o teclado
193: New USB disk at /dev/usb_disk2.
     GiroTron: boot-log worker started; scanning /dev/usb_disk*
```

com `problem_lines=[]`.

### O que ainda falta (medido, nao suposto)

No mesmo ensaio o `dd` do arranque **ainda expira** e o `urb stats` fica em
`submits=0`. Como o `urb_stats_write()` so corre **depois** de
`ddekit_usb_submit_urb()` regressar, isto significa: o pedido do `usb_storage`
chegou ao `usbd`, mas o `ddekit_usb_submit_urb()` **ficou bloqueado** -- porque
o HCD estava ocupado com o **3.o dispositivo** (o rato), cuja enumeracao fica em
`HCD: requesting device descriptor`.

Ou seja: a cadeia ja funciona com teclado + pendrive; o que trava e a
enumeracao do terceiro dispositivo a segurar o HCD.

### Imagem

`_tools/downloads/girotron-15b-usb-controllers-20261127-ii.img`,
SHA-256 `5eb3b732648349a3b35c5c41d0de442a4a8e5b3adf4780ba4b8b636c9771ac75`,
Boot ID `20261127-f68b9e14`.

### Proximo passo

O que falta e o **estado por slot** (o ponto 5 do plano): enquanto o rato
enumera, o HCD nao pode ficar preso ao ponto de o `submit_urb` de outro
dispositivo bloquear. Isto exige `transfer_*`/buffer DMA por slot e o
roteamento do evento por slot/dci, para que a enumeracao de um dispositivo nao
segure as transferencias dos outros.

---

## Ronda jj (2026-11-27): o 2.o controlador xHCI nunca era encontrado

### O que a sonda do HP (imagem `ii`) mostrou

```
USBD: USBD: USB[0] 0.16.0 xHCI class 0c0330 id 1022:7814
USBD: USBD: USB[1] 0.16.1 xHCI class 0c0330 id 1022:7814     <- 2.o xHCI
USBD: USBD: USB[2..6] OHCI/EHCI class 0c0310/0c0320          <- USB 2.0
...
USBD: xHCI[0]: port 1..4 PORTSC=0x000002a0 pp=1 ccs=0 pls=5 speed=0
USBD: xHCI: controller 0 sees no device on any port
USBD: xHCI: candidate 1: no further PCI class 0x0c0330 controller found
```

Duas conclusoes, as duas medidas:

1. **O controlador 0 nao tem nenhum dispositivo** (`ccs=0` nas 4 portas, `pls=5`
   = RxDetect). O teclado/rato/pendrive **nao estao** nesse xHCI.
2. **A procura do 2.o xHCI falhava sempre** -- apesar de o inventario listar
   `USB[1] 0.16.1 class 0c0330 id 1022:7814`. Ou seja, o `usbd` nunca podia
   encontrar o controlador onde os dispositivos provavelmente estao.

### A causa: filtros repostos DEPOIS da chamada

`xhci_find_pci_device()` fazia:

```c
pci = ddekit_pci_find_device(bus, device, function, pci);  /* usa os valores
                                                              preenchidos pela
                                                              chamada anterior */
*bus = DDEKIT_PCI_ANY_ID;      /* <- repostos DEPOIS */
*device = DDEKIT_PCI_ANY_ID;
*function = DDEKIT_PCI_ANY_ID;
```

Como `ddekit_pci_find_device()` preenche `bus/device/function` com o endereco
do dispositivo que encontrou, a continuacao filtrava por **esse endereco
exacto** (0.16.0) e nunca chegava ao segundo controlador. Os filtros passaram a
ser repostos **antes** da chamada.

### Ensaio `diagjj-runtime` (imagem `jj`, pendrive)

Sem regressao no QEMU (que so tem um xHCI):

```
151: USBD-DISPATCH: urb stats (usbd): submits=1 ok=1 err=0 enodev=0 unreg=0
177: New USB disk at /dev/usb_disk2.
     ... submit bulk OUT / submit bulk IN (SCSI a completar)
usb_scan_lines=[..., "DEVMAND-TRACE: service up ok label=usb_disk2 devman_id=2",
                "New USB disk at /dev/usb_disk2."]
problem_lines=[]
```

Sem nenhum `command timed out` no ensaio.

### Imagem

`_tools/downloads/girotron-15b-usb-controllers-20261127-jj.img`,
SHA-256 `bcbe83f2b3db8b00197ffe6e79be552d7d08cfabd51f39fe41a90b44d3f34440`,
Boot ID `20261127-f68b9e14`.

### Proximo passo

Passar a sonda no HP com a `jj` e ler, no `girotron-hdc.log`:

* `candidate 1 is ...` -- agora tem de aparecer (o 2.o xHCI);
* `xHCI: using controller N (M port(s) with a device)` -- **qual** controlador
  tem os dispositivos.

Se nenhum dos dois xHCI tiver dispositivos (`ccs=0` em todas as portas), entao
o teclado/rato/pendrive estao nos controladores USB 2.0 (OHCI/EHCI), que o
`usbd` deixa ao BIOS de proposito: nesse caso o pendrive tem de ir para uma
porta USB 3.0 (azul), ou e preciso `girotron_usb_legacy=1` (perdendo a
emulacao PS/2 que o desktop usa para o input).

---

## Ronda kk (2026-11-27): o rato a congelar o desktop (desenho sem limite)

### O que a sonda do HP (imagem `jj`) confirmou

A correcao do candidato funcionou -- a sonda passou a mostrar:

```
USBD: xHCI: candidate 1 is 0.16.1 class 0c0330 id 1022:7814
USBD: xHCI[1]: port 1..4 PORTSC=0x000002a0 pp=1 ccs=0 ped=0 pls=5
USBD: xHCI: controller 1 sees no device on any port
```

Ou seja: **os dois xHCI tem as 8 portas vazias** (`ccs=0`). O teclado, o rato e o
pendrive **nao estao em nenhum xHCI** -- estao nos controladores USB 2.0
(OHCI `1022:7807`/`1022:7809`, EHCI `1022:7808`), que o `usbd` deixa ao BIOS
para nao perder a emulacao PS/2 que o desktop usa. Conclusao: nesta maquina o
caminho xHCI nunca vera o pendrive. Alternativas: porta USB 3.0 (azul),
`girotron_usb_legacy=1`, ou implementar transferencias no EHCI.

### O congelamento com o rato

O ciclo do desktop redesenhava o ecra **inteiro** a cada lote de eventos:

```c
if (dirty) {
        draw_desktop();
        flush_framebuffer();   /* ~3 MB por write() em /dev/fb0 */
}
```

Um rato PS/2 entrega eventos a ~100 Hz; a 3 MB por frame isso e ~300 MB/s de
escritas no framebuffer e a interface deixa de responder -- "o rato congela o
GiroTron".

Correcao (`frame_deferred()` em `girotron_desktop.c`): antes de desenhar,
verifica com `select(..., 0)` se ha entrada pendente e, nesse caso, **adia o
frame** -- no maximo 4 vezes seguidas, para o cursor continuar a andar. Os
eventos continuam a ser todos processados; so a taxa de desenho e limitada.

### Ensaio `diagkk2-runtime` (imagem `kk`, pendrive + teclado + rato)

```
 22: GiroTron Desktop: pronto em 1024x768
 55: USBD-DISPATCH: urb stats (usbd): submits=0 ok=0 err=0 enodev=0 unreg=0
193: New USB disk at /dev/usb_disk2.
     GiroTron: boot-log worker started; scanning /dev/usb_disk*
     GiroTron: command timed out after 15s: /usr/bin/dd if=/dev/usb_disk2 ...
problem_lines=[]
```

Sem regressao: o desktop sobe, o disco aparece; o `dd` continua a expirar com
tres dispositivos ligados (o problema de serializacao do HCD descrito na ronda
`ii`).

### Imagem

`_tools/downloads/girotron-15b-usb-controllers-20261127-kk.img`,
SHA-256 `8ab5266d307f073594223e4cbfd3259bd8249c05c16d0cc152ecca63cbbbc1a3`,
Boot ID `20261127-50d3c278`.

### Pendente: "precisa teclar para aparecer a interface"

O `girotron-boot.log` mostra `primeiro frame escrito no framebuffer (sem esperar
por entrada)`, portanto o desktop desenha sozinho. Se o ecra so mostra a
interface depois de uma tecla, o atraso esta **antes** do desktop (menu do
carregador) ou o framebuffer nao esta a chegar ao ecra. Falta um dado: o que
aparece no ecra antes da tecla (menu? preto?) e as primeiras linhas do
`girotron-boot.log` nesse instante.

---

## Ronda mm (2026-11-28): o EHCI faz transferencias — o disco USB das portas USB 2.0

### O que a sonda do HP (imagem `ll`) fechou

```
USBD: xHCI[0]: port 1..4 PORTSC=0x000002a0 pp=1 ccs=0 ped=0 pls=5 speed=0
USBD: xHCI[1]: port 1..4 PORTSC=0x000002a0 pp=1 ccs=0 ped=0 pls=5 speed=0
USBD: xHCI: no xHCI controller reports a device
USBD: EHCI/UHCI/OHCI left to the BIOS: ...
```

Oito portas xHCI **todas vazias** (`ccs=0`, `pls=5` = RxDetect) e o `usbd` a
recusar-se a tomar o EHCI (1022:7808). Ou seja: nesta maquina o pendrive esta
numa porta USB 2.0, e um pendrive *high-speed* pertence ao EHCI. Nenhuma
correcao no xHCI podia alguma vez mostrar o disco.

### O esqueleto do EHCI estava a mentir

O `ehci.c` anterior tinha tres defeitos de fundo:

1. lia e escrevia os registos operacionais em offsets absolutos (`USBCMD` em
   0x10) em vez de `BAR0 + CAPLENGTH` (0x20) -- estava a mexer no sitio errado;
2. `setup_stage()` limitava-se a sinalizar o endpoint, sem qTD nenhum: a
   enumeracao lia memoria por inicializar e falhava;
3. nao fazia o handoff de legado (semaforo do BIOS/SMM), pelo que mesmo que
   fizesse transferencias o SMM podia ficar com as portas.

### Implementacao (minix/drivers/usb/usbd/hcd/ehci/ehci.c)

* qTD e qHD de 32 bits com o arranjo que tambem serve os controladores de 64
  bits (5 ponteiros baixos + 5 altos, passo de 64/128 bytes);
* lista assincrona fixa de 8 qHD em anel (`H=1` so no primeiro), um qh por pipe
  (dispositivo + endpoint) para o controlador manter o data toggle;
* transferencias de controlo (cadeia setup/dados/estado, `DATA0` no setup e
  `DATA1` no resto, `DTC=0`) e de bulk (`DTC=1`, o controlador gere o toggle);
* conclusao por polling do bit `Active` do ultimo qTD, com `getticks()` e
  `ddekit_thread_schedule()` (o mesmo modelo do `xhci_wait_transfer`);
* portas: `CONFIGFLAG`, energia (PP), reset com **PR limpo pelo software**
  (o QEMU so executa o reset nesse momento), velocidade decidida pelo `PED`;
* handoff de legado pelo `USBLEGSUP` do `EECP` (pede a posse ao OS e desliga as
  SMIs), como o xHCI ja fazia;
* thread das portas a cada 50 ms: um dispositivo *full/low-speed* fica com
  `PO=1` (controlador companheiro) e **nao se lhe toca** -- e essa emulacao
  PS/2 que serve o `kbdmux`/`mousemux` do desktop;
* `ehci_pci_has_devices()` diz ao `usbd_i386.c` quantas portas tem dispositivo.

### Escolha do controlador (usbd_i386.c)

Passou a escolher **o controlador que ve um dispositivo**:

1. `xhci` sempre primeiro (nao toca na emulacao PS/2);
2. `ehci` **so** quando o xHCI nao ve nada -- e o caso do HP;
3. `uhci`/`ohci` continuam a exigir `girotron_usb_legacy=1`;
4. se nenhum vir nada, fica o primeiro que inicializou (hot-plug continua).

### Quatro correcoes que so apareceram a testar (QEMU)

| Sintoma | Causa | Correcao |
|---|---|---|
| `reset timed out status 0x1101` (PR preso) | o QEMU so faz o reset quando o software **limpa** PR | esperar 60 ms e escrever PR=0 antes de ler o estado |
| `reset port/pspd 1/0` -> recusado | o QEMU deixa `PSPD=0` com um pendrive high-speed | decidir a velocidade pelo `PED` (o EHCI so habilita high-speed) |
| `transfer timed out` no `GET_DESCRIPTOR` | `qTD.bufptr[0]` com o offset da pagina mascarado | guardar o endereco completo (bits 11:0 = offset) |
| transferencia a demorar ~20 s (watchdog do URB) | `ddekit_thread_msleep` no laco de espera | `getticks()` + `ddekit_thread_schedule()` |

### Ensaios

`diagmm7-ehci` (imagem `mm7`, pendrive **so** no EHCI, PS/2 ligado):

```
USBD-TRACE: EHCI: ports/devices 6/1
USBD-TRACE: HCD: requesting device descriptor
USBD-TRACE: EHCI: done actual/token 18/2147519488
USBD-TRACE: HCD: setting device address
USBD-TRACE: HCD: configuration descriptors complete
USBD-TRACE: HCD: enumeration complete
DEVMAND-TRACE: service up ok label=usb_disk2 devman_id=2
New USB disk at /dev/usb_disk2.
USBD-TRACE: EHCI: bulk endpoint/length 2/31   (CBW)
USBD-TRACE: EHCI: bulk endpoint/length 1/13   (CSW)
problem_lines=[]
```

`diagmm7-xhci` (mesma imagem, xHCI com pendrive + teclado + rato): sem
regressao -- `usb_controller=xhci`, `New USB disk at /dev/usb_disk2`,
`problem_lines=[]`. O `dd` do MBR continua a expirar com tres dispositivos
(serializacao do HCD, ja descrita na ronda `ii`).

### Imagem

`_tools/downloads/girotron-15b-usb-controllers-20261128-mm7.img`,
SHA-256 `827e8968f6e9138b3343f88df73211c77fa053dc5c5f9dcad1f64dc131d43f56`,
Boot ID `20261128-0619f258`.

### Proximo passo

Flashar a `mm7` no HP com o pendrive numa **porta USB 2.0** e ler a sonda:
`USBD: active host controller: ehci (1 device(s))` +
`New USB disk at /dev/usb_disk2`. Falta ainda: endpoints de interrupcao no EHCI
(lista periodica), o `dd` com tres dispositivos e o "precisa teclar".

---

## Ronda mm (2026-11-28, continuacao): o rato/teclado USB e o OHCI

### O que foi feito

1. **EHCI com transferencias de interrupcao** (`ehci.c`): o `submit_bulk`
   passou a aceitar `HCD_TRANSFER_INTERRUPT`. O TD vai na **mesma lista
   assincrona** que o bulk (o controlador repete o qTD enquanto o dispositivo
   NAKar, que e o polling que um HID precisa), com qTD proprio
   (`EHCI_QTD_INT`) e um tecto de **250 ms** em vez dos 3 s de uma transferencia
   de massa. No fim de cada transferencia o qTD e desarmado
   (`Active=0`) para um relatorio atrasado nunca cair na seguinte.
   Validado em QEMU (`diagmm9-ehci`): o disco continua a aparecer
   (`New USB disk at /dev/usb_disk2`, `problem_lines=[]`).

2. **OHCI com ED/TD** (`ohci.c` reescrito): pool de *endpoint descriptors*
   (FA/EN/D/S/MPS), *transfer descriptors* encadeados (setup/dados/estado com
   `DATA0`/`DATA1`), lista de controlo (`HcControlHeadED`) e lista de massa
   (`HcBulkHeadED`, tambem usada para os endpoints de interrupcao com
   `BufferRounding`), reset de porta (`PRS`), leitura da velocidade pelo
   `LSDA`, `DoneHead`/`WDH` para a conclusao, thread de portas e
   `ohci_pci_has_devices()`.

3. **Politica de controlador**: `xhci` (sempre) -> `ehci` (se o xHCI nao ve
   nada) -> `uhci`/`ohci` so com `girotron_usb_legacy=1` ou forcados com
   `girotron_usb_controller=...`. Fica com o primeiro que **ve** um
   dispositivo; se nenhum vir, guarda o primeiro que inicializou (hot-plug).

### O que ficou provado e o que nao

| Caminho | Estado (2026-11-28) |
|---|---|
| xHCI: teclado, rato e disco | **funciona** em QEMU (img `mm7`/`mm9`) |
| EHCI: disco USB | **funciona** em QEMU (img `mm7`/`mm9`) |
| EHCI: HID (interrupcao) | implementado; sem dispositivo HS-HID no QEMU para o provar |
| **OHCI: enumeracao/HID** | **NAO FUNCIONA AINDA** |

### O bloqueio do OHCI (medido, nao suposto)

Com `girotron_usb_controller=ohci` (imagem forcada com
`Set-GiroTron-Boot-Options.py`) e `pci-ohci` no QEMU:

```
USBD-TRACE: OHCI: ports/devices 3/3
USBD-TRACE: OHCI: reset port 1/0
USBD-TRACE: OHCI: reset status 257/0            (CCS|PPS)
USBD-TRACE: OHCI: reset wait status 1048835/0   (CCS|PES|PPS|CSC|PRSC)
USBD-TRACE: OHCI: control request/length 6/18
USBD-TRACE: OHCI: timeout bytes 18/0            (3 s)
```

O traco do proprio QEMU (`-trace enable=usb_ohci_*`) mostra que os nossos TD
**sao executados**:

```
usb_ohci_td_pkt_hdr  TD @ 0x2efe7e10 8 of 8 bytes setup r=0 ...
usb_ohci_td_pkt_hdr  TD @ 0x2efe7e20 ... bytes in  r=0 ...
usb_ohci_td_pkt_hdr  TD @ 0x2efe7e30 0 of 0 bytes out r=0 ...
```

Mas nem o `HccaDoneHead` nem o bit `WDH` do `HcInterruptStatus` chegam ao
driver. Ou seja: falta o passo em que o controlador **retira** o TD e publica o
done queue (o `done_count` do QEMU so chega a 0 quando o ultimo TD traz
`DI=0`). Proximo a investigar: o par `HeadP/TailP` (o ultimo TD tem de ser o
`TailP`), o `HcCommandStatus.CLF/BLF` escrito no mesmo frame que o
`HcControlHeadED`, e a possibilidade de o HCCA so ser lido no inicio do frame.

### Imagens

* `...-20261128-mm9.img`  SHA-256 `e96567b50c1584bd89b34dea9fffaa7869b8bbecc4f850d183d2c2ac3bdc544a`
* `...-20261128-mm10.img` SHA-256 `cb29632397a78ba6c722d25ab7adcb9e8d3f2e053d23f9d7393c15f39866135f`
  (Boot ID `20261128-0619f258` nas duas)

### Recomendacao pratica (rato, hoje)

Ligar o rato a uma porta **USB 3.0 (azul)**: e o caminho xHCI, que ja enumera
e entrega os eventos ao `mousemux`. Nas portas USB 2.0 o rato continua servido
pela emulacao PS/2 do BIOS (`pckbd`), que o desktop ja usa. O OHCI fica como
trabalho seguinte.

---

## Ronda mm (2026-11-28, fecho do OHCI): o `TailP` era o ultimo TD

### A causa

O controlador processa TDs **enquanto `HeadP != TailP`**; o `TailP` e o
**sentinela do fim da cadeia** (o `NextTD` do ultimo TD, que e 0), nao o ultimo
TD. O driver punha `tail = ultimo TD`, portanto o **TD de estado** — o unico
com `DI=0`, que faz o controlador publicar o *done queue* — **nunca era
processado**. Resultado: transferencia sempre em `timeout`, sem erro visivel, e
o QEMU a mostrar os outros dois TD a passar (`usb_ohci_td_pkt_hdr`).

---

## Ronda rr (2026-11-29): `tty00` fora do projeto, tudo em ficheiro, e o procedimento único

### O que se fez

Regra nova, escrita em **`PROCEDIMENTO-GERAL.md`** (§1 R1–R3): o diagnóstico de
cada componente vai para um **ficheiro próprio** em `/var/run`; o terminal é, no
máximo, um eco que pode falhar. Tudo o que escrevia em `/dev/tty00` passou a
escrever em ficheiro:

| Ficheiro | Antes | Agora |
|---|---|---|
| `usbd.c` | ficheiro + `usbd_diag_tty_write()` no tty00 | **só** `/var/run/girotron-hdc.log` (macro e função do tty removidas) |
| `libddekit` `usb_server.c` | `open("/dev/tty00", O_NONBLOCK)` por linha | `/var/run/girotron-usb-dispatch.log` |
| `usb_hid.c` | ficheiro + eco no tty00 | **só** `/var/run/girotron-usb-hid.log` |
| `girotron_rawprobe_rc.sh` | tudo para `>/dev/tty00` | `/var/run/girotron-rawprobe.log` |
| `rc.local` (`--desktop`) | `>/dev/tty00 2>&1` | `>>/var/run/girotron-desktop.log 2>&1` |

Exceções mantidas e documentadas: `console=tty00` (console do **kernel** no
multiboot) e `girotron --vga-ui` (o terminal é a interface de texto, não log).

### Verificação (mm30)

```
service/usbd tty00=0
service/usb_hid tty00=0
usbd ficheiro painel      -> 1     (girotron-hdc.log)
usb_hid ficheiro proprio  -> 1     (girotron-usb-hid.log)
libddekit dispatch file   -> 1     (no binário do usbd, lib linkada)
rc: desktop log           -> 1     (girotron-desktop.log)
rawprobe tty00            -> 0
```

Imagem: `_tools/downloads/girotron-15b-final-20261129-mm30.img`,
185 597 952 bytes (177,0 MB), `default=1`, `timeout=60`,
SHA-256 `52a5dcc67ab53fc43ff3363cf0deafc8087b6884b877d58678e3671a3667c7ca`,
`BUILD_MM30_EXIT=0`.

### Cuidado que o build ensinou

O `apply-girotron-minix-patches.sh` deteta se um patch já está aplicado por
**marcas no ficheiro**. Ao remover `usbd_diag_tty_write(prefix, stage)`, a marca
do `minix-3.3.0-usbd-trace-stdio.patch` desapareceu e o build parou com
---

## Ronda ss (2026-11-29): teclado e rato na **mesma** porta azul (xHCI)

### Sintoma reportado

No mm30, com teclado e rato **USB nas portas azuis (USB 3.0)**:

* o **rato funciona**;
* o **teclado só envia teclas quando o rato se mexe**.

A sonda enviada veio do menu **4 (EHCI + OHCI)**, não do 5:

```
GiroTron: USB experimental selecionado no boot (girotron_usb_controller=ehci)
USBD: OHCI: port 1..5 status 0x00000100 empty full-speed
USBD: OHCI: controller ready, 5 root port(s), 0 connected
USBD: EHCI: port 2 PORTSC=0x00001401 pp=1 ccs=1 ped=0 po=0 speed=0
USBD-TRACE: EHCI: reset timed out status 5121/100
USBD: USB device handling finished with message: 'USB device enumeration failed'
```

Leitura: os dispositivos estão no **xHCI** (portas azuis); o EHCI/OHCI não lhes
chega. E o menu 4 só inicializa **um** dos três controladores USB 2.0 do HP
(`0.18.0/0.18.2`; ficam de fora `0.19.0/0.19.2` e `0.20.5`) — registado como `A6`.

### A causa do teclado (encontrada no código, não na sonda)

No `xhci.c` havia **um único buffer DMA** para todos os endpoints:

```
1390: xhci_ring_enqueue(ring, controller->data_physical, length, ...)   /* control */
1443: xhci_ring_enqueue(ring, controller->data_physical, length, ...)   /* bulk/int */
1698: memcpy(buffer, controller->data_memory, length);                 /* leitura  */
```

Com dois interrupt endpoints ao mesmo tempo, o relatório do rato
**sobrescrevia** o do teclado entre a chegada do dado e a leitura. A juntar a
isso:

1. cada URB interrupt que expirava (30 ms, normal num teclado parado) deixava
   um **TRB órfão** no ring — dezenas por segundo;
2. quando a tecla chegava, quem a consumia era o TRB mais antigo, e o evento
   era **descartado** por "slot/dci diferente do URB em curso";
3. no timeout, o evento de endpoint era entregue a
   `controller->driver.active_device` — que é o **último** dispositivo
   configurado, não o do URB.

Resultado: uma tecla só "passava" quando o escalonador estava precisamente a
servir o URB do teclado — o que acontece muito mais vezes quando o rato gera
tráfego. Daí "o teclado só reage ao mexer o rato".

### O que mudou — versão **mm32** (a que ficou)

O mm31 tentou dar **um buffer DMA por endpoint**. Partiu o rato nas portas azuis:
o `usb_hid` mata a instância quando o relatório é curto (`short boot-keyboard
report` → `return -1`), e o caminho do rato deixou de ser o do mm30. **Revertido**
(registado como `F13`).

O mm32 é o mm30 **mais** duas coisas, ambas fora do caminho do rato:

| Antes (mm30) | Agora (mm32) |
|---|---|
| TRB novo a cada URB que expira | `ep_busy[dci]`: reutiliza o TRB pendente — deixa de haver órfãos a "roubar" a tecla |
| evento de outro slot/dci descartado | `ep_done[dci]`: guardado e entregue no URB seguinte **desse** endpoint |
| — | `data_generation`: só entrega se o buffer DMA não foi reutilizado (garante que o dado é genuinamente daquele endpoint) |
| timeout acorda `active_device` | acorda `transfer_device` (o do URB) |

O buffer DMA continua a ser **o global do mm30** e o rato lê exactamente do mesmo
sítio que antes.

Marcador: `xHCI: pending-TRB reuse and out-of-turn completion active (fix
2026-11-29)`.

### Verificação (mm32)

```
#   compile  i386/xhci.o
Compressed root image: 84354090 bytes
BUILD_MM32_EXIT=0
marker pending-TRB reuse -> 1
marker per-endpoint (0)  -> 0     (o buffer por endpoint NAO esta no binario)
tty00 no binario         -> 0
ep_busy[ 6   ep_done[ 5   data_generation 7
buffer por endpoint 0      data_physical em uso 2 (EP0, como no mm30)
```

Imagem: `_tools/downloads/girotron-15b-final-20261129-mm32.img`,
185 597 952 bytes (177,0 MB), `default=1`, `timeout=60`,
SHA-256 `35805ae2e15d64b05ee7eb8d981bf8f70dc83aeabf851178bcb69e276a7c8c5f`.

### Nota sobre a "gambiarra" do movimento +1/-1

---

## Ronda tt (2026-11-29): o travamento **não** era do xHCI — era CPU

### O que o utilizador observou (o dado que faltava)

> "o mouse não funciona e o teclado voltou a travar em **todos os tipos de
> drivers** após **5 ou 6 segundos**"

Duas coisas mudaram o diagnóstico:

1. **todos** os drivers — se o `pckbd` (PS/2) também trava, não é o USB;
2. **5–6 segundos** — é tempo de acumulação, não de enumeração.

### A causa

Os três controladores esperavam a transferência assim:

```c
for (;;) {
        if (completo) break;
        ddekit_thread_schedule();     /* cede, MAS nao dorme */
        if (passou o timeout) break;
}
```

Num endpoint de **interrupção sem dados** (teclado/rato parados) a transferência
expira a cada 30 ms — ou seja, o `usbd` passa a vida dentro desse laço. A thread
do escalonador corre a **prioridade 2, acima da dispatcher (prio 0)**, e a
dispatcher é quem serve o `input`, o `pckbd` e o desktop. Resultado: CPU a 100%
nessa thread e **a entrada morre alguns segundos depois do arranque** — em
qualquer controlador, porque o padrão está copiado nos três (`ehci.c:782`,
`ohci.c:522`, `xhci.c:1229`).

Isto explica também porque o **menu EHCI parecia bom**: ali o EHCI falhava o
reset (`enumeration failed`) → **zero URBs** → zero espera ativa → o rato PS/2
do BIOS funcionava. Não era o EHCI "superior": era o `usbd` parado.

E explica a intermitência do teclado: com o rato a mexer, o URB do rato completa,
o laço sai cedo e a CPU é libertada em rajadas — a janela em que a entrada volta
a funcionar.

### O que ficou (mm33)

O `xhci.c` voltou **exatamente ao mm30** (revertidos `ep_busy`/`ep_done`/
`data_generation`/marcador — `F13`, `S10`). A única mudança, nos **três**
controladores:

```c
if (++spins <= 32u)
        ddekit_thread_schedule();   /* enumeracao/transferencias curtas: igual */
else
        ddekit_thread_msleep(1);    /* timeouts: liberta a CPU */
```

As primeiras 32 voltas mantêm a latência da enumeração; a partir daí dorme-se
1 ms por volta, o que num timeout de 30 ms liberta praticamente toda a CPU.

### Verificação

```
#   compile  i386/xhci.o      #   compile  i386/ehci.o      #   compile  i386/ohci.o
#      link  i386/usbd
BUILD_MM33_EXIT=0
ehci spins -> 1    ohci spins -> 1    xhci spins -> 1
xhci ep_busy/ep_done (0) -> 0
tty00 no binario -> 0
```

Imagem: `_tools/downloads/girotron-15b-final-20261129-mm33.img`,
185 597 952 bytes (177,0 MB), `default=1`, `timeout=60`,
SHA-256 `f6a3941cbba5df3a00cc29b197845248d44ebf7d6ca5acc5b88ec4d3f5fa66c2`.

### O que isto muda na leitura das sondas anteriores

O `usbd` a 100% também explica o `devmand-debug.log` sempre vazio e o
`usb_hid ainda sem log` (`A4`): o devmand e o `usb_hid` são servidos pela mesma
dispatcher que o `usbd` estava a afogar. Vale a pena reavaliar `A1`–`A4` depois
de um arranque com o mm33.
Pedida como plano B. **Não é aplicável no desktop**: `/dev/mousemux` é só de
leitura, por isso mexer o cursor dentro do desktop não gera tráfego nenhum no
USB e não desbloqueia nada. O equivalente correcto é o que ficou no `usbd`: o
TRB não é duplicado e a conclusão não é descartada — o "toque" que faltava.

Se o mm32 ainda falhar, os marcadores dizem onde:
`completion stored for a later URB` / `stored completion delivered` ausentes =
o controlador não está a completar o TRB do teclado; presentes e sem teclas =
o problema está acima (`usb_hid` → `input` → `mousemux`).

### Estado da EHCI (o caminho que o utilizador quer)

O rato que "funciona" no menu EHCI é o **PS/2 emulado pelo BIOS**, servido pelo
`pckbd` — não é o `usb_hid`. Prova na sonda de 10:27:

```
Rato: /dev/mousemux aberto pelo desktop; eventos=1441 destes USB HID=0 PS/2=1441
```

Na sonda de 11:45 (também menu EHCI) os dois controladores estão **vazios**:

```
USBD: EHCI: ports/devices 5/0
USBD: OHCI: ports/devices 5/0
```

Para a EHCI enumerar teclado/rato é preciso (registado como `A6`):
1. os dispositivos estarem nas portas **pretas** (USB 2.0) — nas azuis só o xHCI
   lhes chega;
2. corrigir o `reset timed out` (`PORTSC=0x1401`, com `PR=1`: o bit de reset
   nunca baixa). Sem isto, o dispositivo aparece (`ccs=1`) e cai logo a seguir
   (`root port 2 disconnected`);
3. decidir se o EHCI forçado deve tentar os **três** controladores do HP
   (`0.18`, `0.19`, `0.20`) — hoje só o `0.18` é inicializado.

### Onde está o quê, a partir de agora

| Documento | Papel |
|---|---|
| `PROCEDIMENTO-GERAL.md` | regras (R1–R6), o que é evidência (§2) e o registo `S`/`F`/`A` (§3) |
| `CONTINUAR-PROJETO.md` (este) | diário cronológico |
| `PRINCIPIO-DA-INTERFACE.md` | contrato da interface (importante, nunca bloqueante) |
| `marcos.md` | marcos datados com resultado |
### A correcao (`ohci.c`, imagem `mm12`)

```c
ed->head = (uint32_t)ohci_td_physical(controller, first_index) | carry;
ed->tail = (uint32_t)(last->next & OHCI_ED_DPTR_MASK);   /* sentinela: 0 */
```

E a conclusao passou a ser lida pelo **ED vazio** (`HeadP & ~0xf == TailP`),
ficando o `HccaDoneHead`/`WDH` como provas secundarias. O tamanho lido vem do
**TD de dados** (o de estado tem buffer 0).

### Prova (QEMU, `diagmm12-ohci`, `girotron_usb_controller=ohci`)

```
OHCI: ports/devices 3/3
OHCI: reset wait status 1048835/0        (CCS|PES)
OHCI: control request/length 6/18
HCD: device descriptor complete
HCD: setting device address
HCD: set address urb status ok
HCD: requesting configuration descriptors
HCD: configuration descriptors complete
HCD: setting configuration
HCD: enumeration complete                 (3 dispositivos)
DEVMAND-TRACE: driver usb_storage matched for USB0/intf0
New USB disk at /dev/usb_disk2.
```

Tambem `USBD: USB host startup confirmed after 3s (drivers lancados=1)`.

### O que fica em aberto

* O `dd` do MBR continua a expirar **com 3 dispositivos** (o mesmo problema de
  serializacao do HCD ja registado para o xHCI): os URBs de interrupcao do
  HID seguram o controlador ate ao tecto de 250 ms quando o rato esta parado.
  Proximo passo: baixar esse tecto (20–30 ms) e/ou nao bloquear na enumeracao
  dos endpoints de interrupcao.
* OHCI por omissao continua **opt-in** (`girotron_usb_controller=ohci`): tomar
  o OHCI retira a emulacao PS/2 ao BIOS, por isso a escolha automatica fica
  como estava (xHCI -> EHCI).

### Imagem

`_tools/downloads/girotron-15b-usb-controllers-20261128-mm12.img`,
SHA-256 `abf1cbfb081627724f8d92da5d9e6617ec6c1c09050288056f4f0918cdff09de`,
Boot ID `20261128-0619f258`.

---

## Ronda mm (2026-11-28 09:43): a sonda do HP fechou a causa do rato

### O que a sonda (`sonda-1.txt`, imagem `mm10`) provou

```
USBD: xHCI[1]: port 4 PORTSC=0x000002e1 pp=1 ccs=1 ped=0 pls=7 speed=0
USBD: xHCI: using controller 1 (1 port(s) with a device)
USBD: xHCI: root port 4 em estado transitorio (pls=7 speed=0); a resetar a porta
USBD: xHCI: root port 4 treinou (speed ID 2)
USBD: xHCI: enabled slot 1 for root port 4 (speed ID 2)
USBD: USB device reset completed
USBD: xHCI: control request 6 type 0x80 length 18
USBD: xHCI: control transfer completion 3, 16 bytes
USBD-TRACE: xHCI: control completion code/actual (1=OK, 13=short) 3, 16
USBD: Sending URB setup packet, failed
USBD: Failed to get device descriptor
```

1. O **reset de porta funcionou**: o link treinou (`speed ID 2`) e o slot foi
   activado. O bloqueio do xHCI que vinha da imagem `kk` esta fechado.
2. `speed ID 2` = **low speed**: o teclado/rato do HP esta numa **porta USB 2.0
   ligada ao xHCI[1]**, nao no OHCI. Isso muda o plano: o extremo de entrada
   pode ser servido pelo xHCI.
3. O erro esta no **descritor de 18 bytes**: com MPS 8 chegam 16 bytes e o
   controlador corta com **completion code 3** (o evento reporta 16 de 18).

### A causa e a correcao (`mm11`)

Num dispositivo low/full-speed o descritor de 18 bytes viaja em **tres pacotes
de 8**, e o ultimo e **curto** (2 bytes). O `xhci_submit_control` enviava o
data stage sem:

* `ISP` (**Interrupt-on-Short-Packet**, bit 2 do control word) — sem ele o TD
  nao termina com um pacote curto;
* `TD Size` (bits 21:17) — com 0 o controlador planeia **um** pacote e
  desalinha os restantes.

O mesmo `TD Size` passou a ser calculado para os TRB normais (bulk/HID):
`ceil(length / mps) - 1`, tecto 31. Isto so se notava em low/full speed — o
caminho high-speed (1 pacote) continuou a funcionar em QEMU, o que explica
porque o problema nao aparecia nos ensaios.

### Imagem

`_tools/downloads/girotron-15b-usb-controllers-20261128-mm11.img`,
SHA-256 `a28c32e736e1ed1dbcb2fd0285e953bb387466da515b8da343dd770bf5d8e608`,
Boot ID `20261128-0619f258`.

### Como validar no HP

Na sonda, depois do reset de porta, tem de aparecer:

```
USBD: xHCI: root port 4 treinou (speed ID 2)
USBD: xHCI: control transfer completion 1, 18 bytes
USBD-TRACE: HCD: control endpoint event received
USBD-TRACE: HCD: enumeration complete
```

e depois `usb_hid` a arrancar: `/dev/mousemux` com eventos (o desktop passa a
mexer o rato sem emulacao PS/2). Se o completion continuar em 3, o proximo
dado a recolher e a `portsc` e o `speed ID` **antes e depois** do
`Address Device` (para confirmar que o slot ficou com a velocidade certa).
---

## Ronda nn (2026-11-28): entrada nao bloqueante, ABNT2, modal de drivers e usb_hid universal

### 1. O "trava aos 300" era o desktop, nao o USB

Sintoma no PC real (imagem `mm23`): a interface trava sempre que o registo chega
a "300". O `boot.log` mostrava `aguardando framebuffer e entrada (rato
incluido): tentativa X/300`. Causa: `wait_for_desktop_devices()` exigia
**framebuffer E entrada** (`/dev/kbdmux`), repetia 300x com `sleep(1)` (300 s) e
depois desistia -- `girotron_desktop()` fazia `goto fail` e o desktop **saia**.
Sem desktop nao ha interface nenhuma, e o utilizador so via "300".

Correcao (`girotron_desktop.c`): so o framebuffer e essencial; a entrada e
melhor esforco, `open_input_devices()` ja nao falha quando o `kbdmux` nao abre,
`try_reopen_input_devices()` reabre o que falta a cada 5 s, `input_failed` ja
nao fecha o desktop e o `select()` aceita o caso "sem entrada nenhuma". O
principio ficou escrito em `PRINCIPIO-DA-INTERFACE.md`.

### 2. ABNT2 (teclado portugues) e glifos acentuados

`key_to_char()` era o mapa **US**, o que num ABNT2 troca sete teclas
(`´ ``, `[ {`, `] }`, `ç Ç`, `~ ^`, `' "`, `\ |`). Agora e o mapa ABNT2, com
Shift, Caps Lock, AltGr e **acentos mortos** (agudo/crase/til/circunflexo/trema).
A fonte e 5x7 e nao tem glifos acentuados: em vez de a redesenhar, o
`render_glyph()` **compoe** cada letra a partir do glifo base (as linhas 0-1 das
minusculas estavam livres; o `c`/`C` sobe uma linha para a cedilha caber). A
codificacao usada e Latin-1, portanto continua a ser um byte por caractere e
nada muda nos buffers de texto. Limitacao: as maiusculas acentuadas saem sem
acento (o corpo delas ocupa as 7 linhas).

### 3. Modal de drivers (CTRL+ALT+U)

Pedido: uma modal para gerir os drivers de dispositivos. `draw_drivers_modal()`
mostra o HCD ativo (ultima linha `active host controller` do
`girotron-hdc.log`), os `/var/run/girotron-*.status`, os nós de dispositivos e o
pedido USB, e oferece `RELER` / `ENTRADA` (fecha e reabre `kbdmux`+`mousemux`) /
`FECHAR`. Avisa explicitamente que, com `ehci`/`ohci` ativos, o BIOS deixa de
emular o PS/2 -- que e a causa conhecida do teclado que morre 5-6 s depois de
arrancar (`_tools/resalvas-intel-amd.md` §8).

### 4. usb_hid universal (teclado e rato USB de qualquer HID)

O driver exigia interface "boot" (subclasse 1, protocolo 1/2) e um `SET_PROTOCOL`
bem sucedido -- deixava de fora a maioria dos teclados/ratos de marca. Agora
aceita subclasse 0/protocolo 0, descobre o tipo pelo **HID report descriptor**
(`usb_hid_report_kind()`: Usage Page Generic Desktop + Usage 0x06/0x02), o
`SET_PROTOCOL` e opcional e um relatorio maior do que o de boot e truncado em
vez de matar o driver. O `usb_hid.cfg` ganhou duas entradas genericas
(`usb_hid_any`, `usb_hid_boot_any`) e o `Build-GiroTron-15b-UsbDrivers-Image.sh`
passou a **sincronizar o `usb_hid.c`/`.cfg`/`.conf`/`Makefile`** -- antes nao os
sincronizava, pelo que uma edicao ao driver nao chegava ao build.

### 5. Imagem

`_tools/downloads/girotron-15b-final-20261128-mm25.img`,
SHA-256 `22b806d4d95866ebc1773eb4fec279bfdd8d03555a348d4345fb185054119b18`
(raw-root `bfe94b68f476f77efeb717351e014f67ddc0b311f0f489aa4ee0acc53afb0a42`),
Boot ID `20261128-2c70bdcd`, `timeout=60`, **`default=1`** (GiroTron; HDC USB
auto). O default voltou a `1` de proposito: com o pendrive numa porta USB 2.0 o
menu `4 - USB forcado EHCI` da o disco mas **mata o teclado** (o handoff de
legado desliga a emulacao PS/2 do BIOS), e um produto nao pode arrancar sem
entrada. O EHCI continua no menu e a modal de drivers explica o que fazer.

### Proximo passo (hardware)

1. Arrancar a `mm25` por omissao: a interface tem de aparecer e o registo **nao**
   pode voltar a mostrar "tentativa X/300".
2. Ligar um teclado/rato **USB** (porta azul, xHCI) e ver o `usb_hid`:
   `USB_HID: kind taken from device` e eventos no desktop (`K USB_HID:N`).
3. `CTRL+ALT+U` para a modal de drivers e ler o HCD ativo.
4. Se o teclado do ABNT2 escrever errado, verificar o `kbdmux`/`pckbd` primeiro:
   o mapa so se aplica ao que chega ao desktop.



---

## Ronda oo (2026-11-28): o teste real na `mm25` — cfg do devmand e as portas do xHCI

### Resultado do teste (HP AMD FCH, menu 4 = EHCI, teclado+rato nas portas AZUIS)

A sonda mostrou duas coisas, ambas com causa identificada no código:

1. **`devmand-debug.log` com 3 × `parsing error: syntax error` e zero drivers**
   lançados. Causa: os comentários `#` que a ronda `nn` acrescentou ao
   `usb_hid.cfg`. O lexer do devmand (`usb_scan.l`) **não tem comentários**: o
   `#` é ignorado caracter a caracter, mas as palavras-chave casam em qualquer
   posição e uma palavra solta produz um token fora de contexto. As três linhas
   de comentário com "usb_id" (dentro de "usb_hid") deram exatamente os **três**
   erros. Como o parser rejeita o **ficheiro todo**, o devmand deixou de
   registar o `usb_keyboard`, o `usb_mouse` e as entradas genéricas →
   "keyboard ausente / mouse ausente" na modal (que estava certa).
   **Corrigido**: `usb_hid.cfg` sem comentários; regra escrita no
   `PRINCIPIO-DA-INTERFACE.md` §11.
2. **`EHCI: ports/devices 5/0`, `urb stats submits=0 ok=0`**. O EHCI tem 5
   portas e **nenhum dispositivo**; o `usbd` nunca teve nada para enumerar. Não
   é falha de transferência (o EHCI fazia transferências na `mm7`): é que o
   teclado e o rato estavam nas **portas azuis**, que pertencem ao **xHCI**
   (`1022:7814`), e o menu 4 não inicializa o xHCI. Matriz porta↔controlador no
   `PRINCIPIO-DA-INTERFACE.md` §10.

### Alterações desta ronda

* `minix/drivers/usb/usb_hid/usb_hid.cfg`: comentários removidos (sem outra
  mudança: as entradas `usb_hid_any`/`usb_hid_boot_any` ficam).
* `minix/commands/girotron/girotron_desktop.c`, modal de drivers: mostra agora
  **`HCD ativo: ehci portas/disp: 5/0`** (duas linhas novas do
  `girotron-hdc.log`), os **contadores de URBs**
  (`/var/run/girotron-urbstats`), um **`ALERTA: N erro(s) de sintaxe nos .cfg`**
  quando o `devmand-debug.log` os tem, os nós `usb_kbd`/`usb_mouse` e a dica das
  portas (`Portas AZUIS sao do xHCI; com o EHCI forcado ligue teclado/pen na
  porta USB 2.0 (preta)`). Caixa da modal alargada de 14 para 17 linhas.

### Como usar o menu (não é indiferente)

| Quero | Menu | Porta |
|---|---|---|
| teclado e rato (o que escreve e clica) | `3 - USB forcado OHCI` | preta (USB 2.0) |
| pendrive USB 2.0 high-speed | `4 - USB forcado EHCI` | preta (USB 2.0) |
| pendrive USB 3.0 / portas azuis | `5 - USB forcado xHCI` | azul (USB 3.0) |
| nada disto (deixar o BIOS) | `1 - GiroTron` (auto) | — |

Com `4 - EHCI` o **PS/2 do BIOS morre** (handoff de legado) e um teclado USB
ligado em full/low-speed vai para o OHCI, que não é inicializado: nesse arranque
o sistema fica **sem entrada** (a interface aparece e não fecha — o patch da
ronda `nn` garante isso — mas não se escreve nada).

### Próximo passo técnico: `ehci+ohci` no mesmo arranque

Para ter teclado/rato **e** pendrive ao mesmo tempo. É viável e contido no
`usbd_i386.c`: `usbd_active_controller` só é usado **dentro desse ficheiro**
(confirmado: 6 ocorrências, todas em `base/i386/usbd_i386.c`), pelo que basta
guardar uma máscara de controladores ativos e desativá-los todos no
`usbd_deinit_hcd`. Falta validar que o `hcd.c` e os drivers de HCD coexistem
(o `ehci.c`/`ohci.c` têm estado próprio; o `hcd.c` trabalha por
`hcd_device_state`), o que exige teste em hardware.

---

## Ronda pp (2026-11-28): raiz comprimida (zlib) e dois controladores no mesmo arranque

### O que as duas sondas do menu 5 (xHCI) provaram

```
USBD: xHCI[0]: port 1..4 PORTSC=0x000002a0 pp=1 ccs=0 ped=0 pls=5 speed=0
USBD: xHCI: controller 0 sees no device on any port
USBD: xHCI: controller 1 sees no device on any port
USBD: xHCI: no xHCI controller reports a device; keeping controller 0
urb stats (usbd): submits=0 ok=0 err=0 enodev=0 unreg=0
```

`pls=5` é "Inactive" e `ccs=0` é "sem dispositivo ligado": **nenhuma das 8 portas
dos dois xHCI tem um dispositivo**. Junto com o `EHCI ports/devices 5/0` da
ronda anterior, a leitura é uma só: os periféricos USB deste portátil estão nas
portas **USB 2.0** servidas pelo **OHCI** (teclado/rato, full/low-speed), que
nenhum dos arranques testados ativou. Não há transferência nenhuma do xHCI para
corrigir antes de haver um dispositivo nas portas azuis -- o que há é `ccs=0`.

### 1. Raiz comprimida outra vez (a imagem volta a ser pequena)

`Build-GiroTron-RAMRoot-Image.sh` comprime a raiz com zlib por omissão
(`GIROTRON_IMGRD_COMPRESSED=1`, "Compressing the embedded root image for faster
BIOS USB reads"). A `mm26` foi construída com `GIROTRON_IMGRD_COMPRESSED=0`
("Embedding the uncompressed root image"), e daí os 521 MB. A `mm27` volta ao
default: raiz comprimida com `zlib.compressobj(level=1)` e `IMGRD_COMPRESSED=yes`
no serviço de memória, com a fase `imgrd inflate` no arranque.

### 2. Fim do "um controlador por arranque"

`minix/drivers/usb/usbd/base/i386/usbd_i386.c` deixou de ter
`static int usbd_active_controller` e passou a ter
`static unsigned int usbd_active_mask` (um bit por controlador). Mudanças:

* `usbd_requested_mask()` substitui `usbd_requested_controller()`: aceita uma
  **lista com `+`**, por exemplo `girotron_usb_controller=ehci+ohci`, e continua
  a entender `off`/`none`.
* `usbd_start_controller(index, suffix)` centraliza "inicializar + ver se tem
  dispositivos + marcar o bit".
* **`usbd_start_ehci_companion()`**: depois de o EHCI subir, inicia o **OHCI
  companheiro** e mantém-no **só se ele vir dispositivos**. É o que faz "menu 4
  (EHCI)" passar a dar pendrive **e** teclado/rato no mesmo arranque: o pendrive
  high-speed fica no EHCI e o teclado/rato full/low-speed no OHCI.
* `usbd_deinit_hcd()` percorre a máscara e desativa todos os bits ativos.

Limite honesto: os dois HCDs partilham o `hcd.c` e o escalonador de URBs. O
`hcd.c` trabalha por `hcd_device_state` (não há "controlador atual" global) e
`usbd_active_controller` era usado **só** dentro de `usbd_i386.c`, mas a
coexistência de dois HCDs a fazer transferências em simultâneo **só se prova em
hardware** -- é o que esta ronda pede ao próximo arranque (menu 4, pendrive
numa porta preta e teclado/rato noutra preta).

### Como fica o menu depois desta ronda

| Menu | Controladores | Esperado |
|---|---|---|
| `1 - GiroTron` (auto) | xHCI → EHCI (**+ OHCI companheiro**) → legacy | o primeiro que **vê** um dispositivo; se for o EHCI, o OHCI entra a seguir |
| `3 - USB forcado OHCI` | OHCI | teclado e rato USB (portas pretas) |
| `4 - USB forcado EHCI` | **EHCI + OHCI companheiro** | pendrive high-speed **e** teclado/rato |
| `5 - USB forcado xHCI` | xHCI (os dois, por ordem) | portas azuis; hoje `ccs=0` |

### Artefactos

* `mm27` (intermédia): companheiro OHCI só no modo forçado. SHA-256
  `ac6a74bb...`, 177 MB.
* **`mm28` (a que se testa)**: companheiro OHCI **também no auto**, raiz
  comprimida. `_tools/downloads/girotron-15b-final-20261128-mm28.img`,
  185 597 952 bytes (177,0 MB), SHA-256
  `a824d9f1c2dae03aed37fcf8ee8c522b595861069d5bc1df60cd369f7427dcf4`,
  `default=1`, `timeout=60`, raiz `84 350 535` bytes de `335 544 320`.
---

## Ronda qq (2026-11-28 22:40): a regressão do controlador forçado e o rato

### O que a sonda de 22:40 mostrou (e era um erro meu)

```
USBD: Initializing PCI xhci host controller (forced)
USBD: xHCI: no xHCI controller reports a device; keeping controller 0 ...
USBD: USBD: forced USB host controller xhci not available
USBD-TRACE: USBD: no forced host controller available
USBD: Initializing HCDs, failed
USBD: Starting USBD
USBD: Restarting, not implemented
```

Na ronda `pp` eu reusei `usbd_start_controller()` no caminho **forçado**, e essa
função só marcava o controlador como ativo se ele visse dispositivos. Um xHCI
que não vê nada (as azuis estavam vazias nesta sonda) passava a ser "not
available", `started` ficava 0 e o `usbd_init_hcd()` devolvia `EXIT_FAILURE`.
O `usbd` **não arrancava**: sem escalonador de URBs, sem devman, sem varredura
de portas -- o rato nunca podia aparecer, nem ligado a mão ao lado do teclado.
Isso explica também a intermitência: o handoff do EHCI tira o teclado ao BIOS e,
com o usbd morto, ninguém o serve; o BIOS recupera-o e volta a perdê-lo.

Correção (`usbd_i386.c`): `usbd_start_controller()` ganhou
`require_devices` e `devices_out`.

* **forçado** (`require_devices=0`): basta o `pci_init()` correr bem. Fica
  ativo mesmo com 0 dispositivos e escreve no log
  `forced and active with no device yet; it stays up so a device plugged later
  is enumerated` -- é o hot-plug que faltava.
* **auto** e **companheiro OHCI** (`require_devices=1`): continuam a exigir
  dispositivos, porque aí há alternativas para escolher.

### O rato sem visibilidade: o log do usb_hid ia para /dev/tty00 (errno 5)

`usb_hid.c` escrevia o traço em `/dev/tty00`, que nesta máquina responde
`errno 5 (EIO)` -- todo o diagnóstico do HID se perdia. Agora
`usb_hid_line()` escreve primeiro em **`/var/run/girotron-usb-hid.log`**
(`O_APPEND|O_CREAT`) e só depois tenta o `tty00` como eco. É esse ficheiro que
diz, sem adivinhação:

* `announcing input device as mouse` / `as keyboard` -- o tipo reconhecido;
* `input server configured` -- o serviço `input` aceitou o driver;
* `input server did not configure this driver` -- o `input` recusou (aí o
  rato não aparece mesmo que o USB enumere).

O rc passou a resumir no `boot.log` (sem despejar linhas para o terminal, que
já tinha parado o serial numa ronda anterior):

```
GiroTron: usb_hid log linhas=... teclado=... rato=... configurados=...
```

### A intermitência do teclado com EHCI + OHCI

Duas causas distintas, ambas visíveis na sonda de 22:40:

1. **A regressão acima** -- com o `usbd` morto não há quem sirva o teclado USB
   depois do handoff; daí o "ativava e desativava".
2. **A emulação USB legacy do SMM** -- o OHCI não tem "legacy support" no
   config space como o EHCI/xHCI (o handoff padrão não existe). O BIOS continua
   a servir o teclado/rato USB no 8042 e a injetá-los como PS/2 enquanto o
   `usb_hid` também os injeta no `kbdmux`/`mousemux`: o resultado é o teclado a
   piscar. Desligar essa emulação é mexer no SMBus/chipset (registos de
   "USB Legacy Support" do FCH AMD) -- não se faz às cegas, sem hardware para
   provar cada passo.

Teste que separa as duas: **menu 3 (OHCI sozinho)**. Se aí o teclado também
piscar, é o SMM (2); se ficar estável e o rato trabalhar, o problema era (1).

### Sequência certa de arranques para o próximo teste

1. **menu 3 - OHCI**, teclado **e** rato nas portas pretas USB 2.0
   (um só HCD, sem handoff do EHCI a estorvar).
2. **menu 5 - xHCI**, com os dois nas portas azuis (agora o usbd fica vivo
   mesmo com 0 dispositivos, portanto o hot-plug funciona: ligar depois de
   arrancar também conta).
3. **menu 4 - EHCI (+ companheiro OHCI)**, com o pendrive numa preta e o
   teclado/rato noutra -- é o caso "dois HCDs".

## Relato da uiT: descoberta e montagem FAT/NTFS

O utilizador informou que `girotron-15b-uiT-key1-20261202.img` inicia, mas o
Eolita não monta discos FAT/NTFS. A restrição permanece: não mexer no boot.

Foi encontrada uma falha no código do catálogo do Eolita: `eolite_scan_sources`
usava `static done`, portanto um dispositivo cujo nó surgisse depois da
primeira varredura ficava invisível até ao próximo arranque. A varredura agora
é repetível, deduplica as fontes e é executada em cada atualização F5. Também
foram preservados os resultados de montagem de FAT e NTFS separadamente na
mensagem de erro. A extração da uiT confirma que a imagem original ainda contém
a mensagem antiga `%s: FAT nem NTFS (%d)`.

Não há reprodução nem log que prove que a janela temporal foi a causa no
hardware. Uma tentativa de build foi descartada porque o construtor alterou
`girotron_usb_experimental` no registro de boot; a uiT original e os arquivos
de boot do projeto não foram alterados. Próximo passo: preparar um caminho de
build que preserve o registro de boot, gerar uma imagem de teste separada e
validar F5 após os nós em `/dev` aparecerem, testando FAT e NTFS e anotando os
códigos `FAT=`/`NTFS=` se falhar. A pasta do projeto não contém repositório Git,
portanto não foi criado commit.

### Atualização — candidata uiU com `BOOT.CFG` preservado (2026-12-02)

Foi adicionado ao substituidor de ramroot o modo `--preserve-boot-config` e o
wrapper uiT/uiU passou a usá-lo. O modo conserva `BOOT.CFG` byte a byte, mas
continua podendo recalcular PVD, MBR, partições e tamanho da imagem se o módulo
exigir expansão. A candidata foi criada separadamente, sem sobrescrever a uiT:

- Arquivo: `_tools/downloads/girotron-15b-uiU-eolite-rescan-20261202.img`
- Tamanho: 185597952 bytes
- SHA-256: `6a192ff1f88841b361c3b518860d72947393d2cbfaee13031920c6f1246a4e45`
- `BOOT.CFG`: idêntico à uiT; SHA-256 `3c5342c0fc15f64c8d0f126935dca733cb089fe5d5e1fd80558769bf01c7c77f`; build ID `20261202-5cab9c81`
- Módulo Eolita extraído: contém `fontes/lista atualizadas` e `FAT=%d NTFS=%d`; a mensagem antiga `%s: FAT nem NTFS (%d)` não está presente.

Os testes do substituidor (6) e o build da imagem passaram. O teste ainda não
foi feito em boot real ou hardware; falta pressionar F5 após os nós de disco
aparecerem e testar uma partição FAT e uma NTFS.

### uiV — política xHCI/EHCI e partições USB (2026-12-02; insuficiente em hardware)

Foi aplicada a condição que faltava no laço `auto`: xHCI é iniciado primeiro;
EHCI só entrava se xHCI não inicializasse ou reportasse zero dispositivos. O
ensaio real da uiV confirmou que essa política ainda congelava o input em
algumas máquinas; portanto, esta tentativa não é a política vigente.

O scan do Eolita também deixou de parar no primeiro nó de partição USB
encontrado. Agora inclui todos os nós `usb_disk0..3p0..3` existentes e só lista
o disco inteiro quando nenhum nó de partição foi encontrado. `EOLITE_SOURCES_MAX`
passou de 24 para 40 para caberem todas as partições ATA/USB conhecidas.

A imagem uiV foi construída separadamente, baseada na uiU, e a extração do
RAM-root confirmou os marcadores novos da política. A verificação terminou em
`VERIFICACAO: OK`; os 32 testes de contrato, `FAT32_TESTES_OK` e
`NTFS_TESTES_OK` também passaram. O `BOOT.CFG` da uiV é byte a byte igual ao da
uiU (SHA-256 `3c5342c0fc15f64c8d0f126935dca733cb089fe5d5e1fd80558769bf01c7c77f`).

Imagem: `_tools/downloads/girotron-15b-uiV-eolite-usb-policy-20261202.img`,
185597952 bytes, SHA-256
`aef3dab1887e9fd7ad4f59879befd280aa8c58a76a202dd7680ac339237c2583`,
Build ID `20261202-5cab9c81`. uiT e uiU foram preservadas. Ainda falta validar
em hardware real que o dispositivo enumera e que o Eolita monta e navega em
volumes FAT e NTFS; os testes de host e a verificação da imagem não substituem
esse ensaio.

### Correção após relato do ensaio uiV

O modo USB `auto` agora inicializa apenas xHCI. EHCI/UHCI/OHCI permanecem com o
BIOS para preservar a emulação PS/2; controladores legados exigem o opt-in
`girotron_usb_legacy=1` ou seleção forçada explícita. No Eolita, o Goto ganhou
controles de paginação para alcançar todas as partições/discos e o comando
`G:` reposiciona essa lista. Uma falha ao montar FAT e NTFS não é mais
substituída por uma tentativa de listar um backend desmontado; os códigos
FAT/NTFS e o caminho do dispositivo ficam visíveis, sem serem sobrescritos
pela mensagem inicial da janela.

Os novos testes de contrato cobrem essas regressões. Falta compilar e validar a
imagem candidata e, sobretudo, testá-la no equipamento real: os testes host não
provam que o controlador criou os nós de bloco nem que os discos específicos
montam.

## R46 — estado atual da linha SYS_AI (2026-12-04)

R46 substitui as imagens anteriores como base para futuras modificacoes. Foi
construida a partir da uiW
`girotron-15b-uiW-eolite-safe-xhci-20261202.img`
(SHA-256 `cea038ec0ad588c54091334dee080d1f2783e0ff37d3e6cc3399be6aab8931f6`),
preservando `BOOT.CFG`. A imagem R46 tem 185597952 bytes e SHA-256
`1222012cbbf2554ba9bdb11517e4f97b43f4e4208ffdbfa9f3bcaaf10da53332`.

No QEMU, o primeiro frame do desktop ficou visivel e a prova composta terminou
em `SYS_AI_KERNEL_TEST: PASS` (inclui migracao nos quatro CPUs e operacoes de
janela fisica dentro do alcance atual). A antiga prova AVX foi marcada
incorretamente como PASS porque aceitava status externo `240` quando aparecia
uma mensagem de sucesso. A auditoria derivada da R46 v4 corrigiu esse criterio:
os seis registros de comparacao YMM tiveram valores esperados e observados
iguais, e `waitpid` confirmou que o filho AVX saiu com codigo 0; porem o comando
externo `/usr/bin/minixai avx-test`, observado por `run_with_timeout`, ainda
retornou `240`, portanto o resultado geral e FAIL. Esse status nao e o retorno
do filho nem uma falha de comparacao AVX. `minixai_exit.c` (override de
`_exit()` com `PM_EXIT`, `SIGKILL` e `pause`) e uma pista, ainda sem causa
confirmada. Nao declarar AVX aprovado ate explicar o status e repetir com
retorno externo zero.

Auditoria: `_tools/test-results/girotron-v13-r46-avx-exit-audit-v4-20261204.serial.log`.
Captura do desktop: `_tools/test-results/girotron-v13-r46-avx-exit-audit-v4-20261204.png`.

PAE permanece nao implementado (`pae=0`, `phys_high=0`); a R46 nao acessa RAM
acima de 4 GiB. Eolita FAT/NTFS, AHCI e input/USB no hardware fisico nao foram
validados nesta imagem. O wrapper SYS_AI ainda aponta para uiW e deve ser
atualizado para R46 antes de gerar a proxima imagem. O registro completo e as
limitacoes estao em [limites.md](./limites.md).

## Resultado final do SMP uiW — QEMU quatro CPUs (2026-12-05)

Imagem final de teste:
[`girotron-15b-uiW-smp-final-4cpu.img`](./_tools/downloads/girotron-15b-uiW-smp-final-4cpu.img),
185597952 bytes, SHA-256
`9770e0b8816e310319fa3039c93a1524e164a2503539d7d17c9ad457a76f8bf3`.
O manifesto registra `stage=SMP`, `features=["smp"]`, só `KERNEL` alterado,
módulos restantes preservados e o `BOOT.CFG` de
`girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4.img`
(SHA-256 `4a7b7e0e233b89ea05730649800b8a8a9abf758b6273b40e0f84371a564d0b2f`).

O teste final foi executado com QEMU visível, `-smp 4`, `Opteron_G5`, TCG
multithread e xHCI. Resultado **PASS**: interface completa 1280×800 detectada
em 74 s, execução de 96 s, sem STOP, reset ou encerramento antecipado.
Captura:
[`girotron-uiW-smp-final-4cpu-150s-visible.png`](./_tools/test-results/girotron-uiW-smp-final-4cpu-150s-visible.png);
resultado:
[`girotron-uiW-smp-final-4cpu-150s-visible.results.txt`](./_tools/test-results/girotron-uiW-smp-final-4cpu-150s-visible.results.txt);
serial:
[`girotron-uiW-smp-final-4cpu-150s-visible.serial.log`](./_tools/test-results/girotron-uiW-smp-final-4cpu-150s-visible.serial.log).
Uma coleta QMP na imagem instrumentada de hash idêntico confirmou
`ap_cpus_booted=3`, boot stages `[0,10,10,10]` e startup stages `[0,4,4,4]`.

A tentativa anterior limitada a 65 s foi um FAIL de timeout, não evidência de
pane: a mesma linhagem só mostrou o desktop após 69 s no teste anterior e 74 s
nesta repetição. Tentativas anteriores que pararam na tela VBE pertencem a
imagens/estados de patches diferentes e permanecem falhas históricas; não
reaproveitar seus módulos. A lista exata do stack SMP está em
[`apply-girotron-minix-patches.sh`](./minix/patches/apply-girotron-minix-patches.sh)
e em [`limites.md`](./limites.md).

Este resultado aprova somente SMP/desktop no QEMU. Não aprova boot físico,
PAE nem AVX; eles permanecem pendentes e não fazem parte da candidata final.

## Tentativa inicial de isolamento SMP na uiW — histórica, superada

A tentativa anterior `girotron-15b-uiW-smp-stage1.img` nao chegou ao desktop:
QEMU mostrou tela preta com a mensagem azul do framebuffer VBE e nao produziu
marcadores de interface. Esse resultado continua sendo FAIL para aquela imagem
e estado de patches; foi superado pela candidata final registrada acima, mas
nao deve ser confundido com ela. A imagem uiW original permanece imutavel.

`_tools/replace_girotron_ramroot.py` agora aceita `--module-file NAME=PATH`
para integrar um payload de modulo individual sobre essa base. Use
`--preserve-boot-config --stage SMP --feature smp=1 --feature pae=0
--feature avx=0 --manifest <arquivo.json>`. O manifesto registra hashes da
imagem base e de saida, fontes integradas, tamanhos e SHA-256 de cada modulo,
modulos alterados/inalterados e a verificacao byte a byte do `BOOT.CFG`.
Overrides diretos recusam operar sem preservacao exata do `BOOT.CFG`.

Teste host: `_tools/tests/test_replace_girotron_ramroot.py` comprova que
integrar somente `KERNEL` altera somente esse modulo e que o `BOOT.CFG`
continua igual. Naquela etapa inicial, isso ainda nao validava o boot visivel.
A aprovacao posterior exige e possui a captura do desktop na imagem final
documentada acima. O modulo `KERNEL` integrado deve ter origem e hash
registrados no manifesto, sem reaproveitar os demais modulos da imagem SMP
que falhou.---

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
## Ronda s (2026-12-20b): relatorio do PC real -- 1366x768, BOOT.CFG,
FUNDO no Eolita, Associacoes com foco/X e icone de som

Ver `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.21 e §8.22 (implementacao,
ensaios e hashes). Resumo do que mudou em
`minix/commands/girotron/girotron_desktop.c`:

- `video_mode_rows[]` passa a incluir `1366x768` (acima de 1024x768); o
  layout do modal saiu dos numeros a mao para macros `VIDEO_ROWS_Y`,
  `VIDEO_CORES_Y`, `VIDEO_BPP_Y`, `VIDEO_IMPLANT_Y` e `VIDEO_MESSAGE_Y`.
- BOOT.CFG: `video_bootcfg_devices[]` + `video_bootcfg_open()` procuram o
  ISO9660 em `c0d0p0`..`c0d3p0`, `usb_disk0`..`usb_disk3` e `p1`..`p3` (no HP
  o `/dev/c0d0p0` e' o disco interno, nao o ISO -- era o "ERRO 2").
- Eolita: botao `FUNDO` (`EOLITE_TBTN_WALLPAPER`) fixa a imagem aberta como
  fundo do ambiente de trabalho, esticada a todo o ecra
  (`wallpaper_set_from_eolite()` / `wallpaper_draw()`).
- Associacoes: bordas com cor de foco, "X" a' direita de cada linha
  (`assoc_click()`/`assoc_delete_row()`, ligados em `click_window`) e DELETE
  no teclado quando o foco esta' na lista.
- Icone de som: `som_icon_box()` encosta o SOM a' esquerda do icone de
  reiniciar/desligar e `handle_click()` testa esse icone primeiro -- o SOM
  deixou de comer o clique do modal de reinicio/desligar.

- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `3c9f44e6f2c32502fd7fec43932d4c5414cb343aed8248745e293d00bffd173e`;
  `usr/bin/girotron` sha256
  `29fbd8948b8d47079a446ec0a8590d3297550a05665748e9f440b78528870cd7`;
  `usr/etc/rc.local` 109963 B `10bf8f898e462fd3…` (intacto);
  `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.
- Ensaio S23: `test-results/s23-6.png` (seis resolucoes), `s23-14.png`
  (1366x768 escolhida), `s23-16.png` (IMPLANTAR + modal de reinicio),
  `s23-20.png` (cancelar repoe o BOOT.CFG). Ensaio S24: `s24-1.png` (SOM e
  icone de reiniciar/desligar em caixas separadas).

## Ronda t (2026-12-20c): lentidao ao montar as particoes do HD -- rede
so' a pedido, hdaudio fora do boot e log do devmand limitado

Sonda do operador (14:37) + relato de lentidao. Detalhe completo, testes e
hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.23. Resumo:

- **Rede**: o `/etc/girotron-netinit` recusa qualquer execucao sem
  `GIROTRON_NET_REQUEST=1` (marca que so' o `net_activate()` do desktop
  poe: comando `inet`/`rede` no console, botao INET do modal de drivers ou
  APLICAR do modal de internet). Sem marca escreve
  `DESATIVADA (a pedido: inet/rede no console)` e sai.
- **rc.local** (autorizado pelo operador): `girotron_start_hdaudio` ->
  `girotron_prepare_audio` (so' /desktop/sons, WAV e atalho /sons; sem
  MAKEDEV nem `service up /service/hdaudio`) e o bloco `girotron_net_auto`
  removido. Novo sha de referencia do `usr/etc/rc.local`: 108945 B,
  `59a01fedc684f697…` (era 109963 B / `10bf8f89…`). O
  `_tools/Make-Llama2Image.sh` passou a instala-lo.
- **devmand**: `--verbose` passou a opcional (`GIROTRON_DEVMAND_VERBOSE=1`)
  e o log roda para `.1` acima de 1 MiB -- o ficheiro chegava a 41 MB em
  ~2 min (uma linha por handle_event) e essa escrita no MFS atrasava tudo.

- Ensaios: 142 OK nas suites do desktop/rede/devmand; `Verify-GiroTron-
  Final-Image.sh` -> VERIFICACAO: OK; S26 (`test-results/s26-1.png`) com o
  icone SOM amarelo (sem /dev/audio) e, no despejo da RAM: marcador
  `GiroTron: rede a pedido (inet/rede no console; nada no arranque)`,
  zero linhas `== rede (pos-desktop): ...`, zero `HDAudio ativo` e
  `diag: scan /dev (discos) 0 ms` / `diag: total 0 ms`.
- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `210eef1e7bba939636ec27fac523e8753d9333f7a4f1fc98fe36d63caac01125`;
  `usr/bin/girotron` sha256 `ac1f4d4c…`.

## Ronda u (2026-12-20d): `inet` sem driver e rato lento, montagem lenta,
atalhos que travam e painel do monitor sem gravar

Detalhe, testes e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.24.

- **`inet`/rato**: o `girotron-netinit` deixou de montar o procfs
  (`service up procfs` + `mount -t procfs` + `sleep`) e de esperar 5x1 s;
  tenta os drivers por ordem `rtl8169 e1000 rtl8139 virtio_net` com tecto de
  **4 s** cada (era 12) e o inet com **8 s** (era 15); `bounded` faz
  TERM+KILL sem o segundo de espera. O VFS/RS sao servidores unicos -- era
  isso que deixava o rato lento durante o comando.
- **montagem das particoes**: a sonda de volumes passou a **uma** ronda
  automatica (`EOLITE_DIAG_RETRIES 1`); as seguintes so' a pedido
  (abrir o Eolita / F5).
- **atalhos do ambiente de trabalho**: o `desktop_icons_rescan()` saiu do
  ciclo de 2 s (travava o rato e, quando o `opendir` falhava, zerava a lista
  -- o "poe e tira"). Agora: 10 s por diferenca de ticks, sem zerar a lista
  quando o `opendir` falha, refeito no fim da sonda de volumes e no
  `eolite_drop()`; registo `ambiente: N icone(s) em /desktop` quando muda.
- **painel do monitor (registo persistente)**: `video_bootcfg_scan_iso()`
  procura a assinatura `CD001` nos primeiros 256 KiB e o `base` do volume
  passa a ser somado a todas as leituras/escritas do `BOOT.CFG`
  (`video_bootcfg_locate(fd, base, ...)`, `video_bootcfg_write()`, backup e
  reposicao no mesmo volume).

- 146 OK nas 6 suites; `Verify-GiroTron-Final-Image.sh` -> OK; ensaios S27..S31
  (o icone `sons` aparece em `test-results/s31-2.png` depois da sonda).
- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `8e4f00d7d65de6273d295e7703962f3219aa9630d6ac2c5d4875b45f52869ae4`;
  `usr/bin/girotron` sha256 `e9e32af7…` (761268 B); `rc.local` 108945 B
  `59a01fed…`.

## Ronda v (2026-12-20e): sonda de volumes a pedido, registo persistente do
modo de video (LBA 1) e o auto (opcao 1) do boot

Detalhe, testes e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.25.

- **Lentidao do HD / sonda a pedido**: `eolite_diag_child` deixou de abrir,
  montar e medir (espaco livre) as particoes do HD no arranque e nas rondas
  de fundo. Sem `eolite_diag_full` (F5) e sem `eolite_diag_target` (a
  unidade clicada), faz apenas o recenseamento de nomes (`/dev` + tabela de
  particoes, ~16 ms) e anuncia as unidades em `src|`. O **botao esquerdo
  numa unidade** do Eolita chama `eolite_diag_request(device)` -- so' essa e'
  aberta/montada/medida. Resumo: `N a pedido (clique/F5)`.
- **Registo persistente do modo de video**: `video_record_write()` grava no
  **LBA 1** do disco fixo (AHCI, `/dev/c0d0`..) `"GTVESA01"` + largura +
  altura + bpp + soma (so' se o MBR tiver 55AA e a 1a particao comecar em
  LBA >= 2). O monitor (`boot2.c`: `girotron_vesa_record()`) le o LBA 1 dos
  discos 0x80..0x83 e `vbe_override_set()` (vbe.c) faz o modo do registo
  mandar sobre o `vesa` do BOOT.CFG; backup e reposicao no cancelar.
- **Auto (opcao 1) do boot**: era `vesa on`; o modo automatico caia em
  800x600 e o framebuffer do GiroTron recusa-o (`aguardando framebuffer ...
  errno 22` -- ensaio S32) e a interface nao abria. `tmp-menu7-patch.py`
  passa a gerar a opcao 1 com `vesa 1024x768x32` (linha do mesmo tamanho),
  com `girotron_usb_controller=ehci+ohci`.
- **Proteccao**: o painel e o monitor (`vbe_override_set`) recusam modos que
  nao 1024x768 (16/32 bpp) -- o framebuffer do GiroTron so' abre nesse modo;
  o registo nunca deixa a maquina sem interface.

- 149 OK nas 6 suites; `Verify-GiroTron-Final-Image.sh` -> OK; ensaios S32
  (registo lido; 800x600 nao abre) e S33 (1024x768x32 abre: `s33-2.png`).
- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `3711b495506e8290ff94bd47bf9cde1f92aaace41862b6a1693ab5163e39edce`;
  `usr/bin/girotron` 765555 B `c5ce947f…`; `BOOT` 98796 B; `rc.local`
  108945 B `59a01fed…`.

## Ronda w (2026-12-20f): aceitar 1366x768 e outras resolucoes -- bug da
direccao do ioctl no fb_query

Detalhe, provas e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.26.

- **Causa**: o `fb_query()` do desktop montava `FBIOGET_VSCREENINFO` com
  `0x80000000` (IOC_IN, o bit do `_IOW`). Em MINIX `_IOR` e' IOC_OUT =
  `0x40000000`; o servico fb respondia ENOTTY (errno 25) e o desktop caia
  no `FBIOPUT_VSCREENINFO` com 1024x768 fixo -- que o servico so' aceita se
  for o modo do arranque. A 1024x768 funcionava por acidente; a 800x600 (e
  qualquer outro modo) dava `aguardando framebuffer ... errno 22` e a
  interface nunca abria. O fb e o kernel nunca recusaram os modos.
- **Correccao**: `fb_query()` usa IOC_OUT (0x40000000) nos GET; mantem
  IOC_IN como compatibilidade; diagnostico permanente no
  `open_framebuffer()` (etapa + valores); limitacao "so' 1024x768" retirada
  do painel e do `vbe_override_set`.
- **Ensaios**: S36 (800x600x32 abre: `s36-1.png`), S37 (1366x768x32: o
  firmware do QEMU nao tem o modo -> fica o 1024x768 do BOOT.CFG:
  `s37-1.png`), S38 (1280x1024x32 abre: `s38-1.png`).
- 150 OK nas 6 suites; `Verify-GiroTron-Final-Image.sh` -> OK.
- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `a2907dc49fcb431390352088ad853206edf2a04b3fba2adf290ffeb7647653f5`;
  `usr/bin/girotron` 765555 B; `BOOT` 98796 B; `rc.local` 108945 B
  `59a01fed…`.

## Ronda x (2026-12-21): senha de arranque no LBA 2 (`senha` no shell e no
console, confirmacao antes da interface) e trava do OHCI (kbd + rato)

Detalhe, testes e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.27.

- **Senha**: registo de 512 B no **LBA 2** do disco fixo (3..8 e USB como
  alternativa): `GTPASS01` + versao/kdf/iteracoes + salt(16) + hash(32) +
  CRC32. Comando `senha <senha>` (e `senha limpar`) no **shell** e no
  **console**; repetir gera novo salt/hash e reescreve o LBA. O monitor
  (`girotron_pass_record`, BOOT 99236 B) anuncia o registo no arranque.
- **Confirmacao antes da interface**: `password_lock_init()` le o registo;
  como o `ahci` sobe depois do desktop, fica pendente com o ecra neutro
  "a verificar o disco (senha)..." e `password_lock_poll()` repete 1x/s
  (desiste aos 60 s). Com registo: ecra "GIROTRON - SENHA" (teclado so' no
  campo, rato so' move o cursor, penalizacao nas tentativas erradas); senha
  certa liberta a interface.
- **OHCI kbd+rato**: `transfer_lock` (sem 1) no `struct ohci_controller`,
  tomado em `ohci_run` e libertado em `out:` -- a tabela periodica do HCCA e'
  unica e `ohci_periodic_list_link` zera-a; sem a trava o teclado e o rato
  apagavam o ED um do outro (`interrupt transfer failed ... cc=8`).
  `service/usbd` reconstruido (`69f1a7ee...`).

- 156 OK nas 6 suites; `tmp-test-pass-crypto.py` -> `crypto: OK` (SHA-256,
  KDF e CRC32 iguais a hashlib/zlib); `Verify-GiroTron-Final-Image.sh` -> OK.
- Ensaios S41/S43: `s41-1.png` splash, `s41-4.png` ecra de bloqueio,
  `s41-6.png` "SENHA INCORRECTA (1)", `s41-7.png` interface libertada com
  `girotron`.
- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `38932f46c9de4a67e8e7df69b54bcb5eedf1218ce67da3f6774a0d9d9ce0a8c5`;
  `usr/bin/girotron` 774480 B `6c4ce2ec…`; `service/usbd` 197418 B
  `69f1a7ee…`; `BOOT` 99236 B; `rc.local` 108945 B `59a01fed…`.

## Ronda y (2026-12-21b): a senha de arranque passou para o monitor (antes do
menu 1..7, so' o LBA 2), SHA-256 no BOOT, sem ecra de bloqueio e validacao do
tamanho da senha na escrita

Detalhe, testes e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.28.

- **Monitor** (`sys/arch/i386/stand/boot/boot2.c`): novo KDF local (SHA-256
  iterado com salt, igual ao do desktop), `girotron_pass_record()` a ler
  **apenas o LBA 2** (int 13h via `readsects`, discos `0x80..0x83`,
  `BIOSDISK_TYPE_HD`), `girotron_pass_read()` (teclado com `getchar_ex()`, eco
  `*`, Backspace/Ctrl+U), `girotron_pass_check()` (comparacao em tempo
  constante) e `girotron_pass_gate()`: `Senha: `, 3 tentativas
  (`GIROTRON_PASS_TRIES`), "senha incorrecta (n/3)" e, ao fim das 3,
  "arranque bloqueado" + `wait_sec(3)` + `reboot()`. Chamado em `boot2()`
  **antes** de `doboottypemenu()`; desapareceu o aviso "registo de senha
  presente" e o laco de LBAs 2..8.
  * Cuidado com o `printf` do stand: nao suporta largura -- `"0x%02x"`
    desalinhava os argumentos (imprimia `LBA 129`); usa-se `"0x%x"`.
- **Desktop**: removido todo o ecra de bloqueio (`password_lock_init/poll/key`,
  `draw_password_splash/lock`, `pass_record_load/parse/verify` e o estado
  associado, incluindo os call sites em `draw_desktop`, `handle_key`,
  `process_mouse_events` e no ciclo principal). A interface entra directamente.
- **Tamanho da senha**: `PASS_RECORD_HEADER 64U` e
  `PASS_MAX_TEXT = 512 - 64 = 448`. `senha <senha>` (shell e console) recusa
  acima disso com `senha demasiado longa: N caracteres (maximo 448 para caber
  no LBA 2)` (antes truncava em silencio); `pass_record_write()` tem a mesma
  guarda (`-4` defensivo).
- 62 OK no `test_girotron_eolita_ui.py` (5 testes da senha reescritos);
  228 de 234 no total -- as 6 falhas sao pre-existentes e fora do ambito
  (4 `test_girotron_net_pci`, 2 `test_run_girotron_qemu_image`).
  `tmp-test-pass-crypto.py` -> `crypto: OK` tambem para o KDF do BOOT;
  `Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.
- Ensaio **S42** (`_tools/tmp-qemu-eolita-s42.sh`, q35 + Opteron_G5 sem
  AVX/FMA + `ati-vga` + `pci-ohci`/usb-kbd/usb-mouse; disco 1 com VBE no LBA 1
  e senha `girotron` no LBA 2): `s42-1.png` pedido de senha no monitor,
  `s42-2.png` "senha incorrecta (1/3)", `s42-4.png` "senha aceite" + menu 1..7,
  `s42-5.png` interface 1024x768 sem bloqueio.
- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `8bc7a6c2b75a67fbf4bc3eb92606f27199b229e0d861907f893801d4f87b4d49`;
  `BOOT` 101 740 B `760255be…`; `usr/bin/girotron` 769 885 B `c60b98ce…`;
  `service/usbd` 197 418 B `69f1a7ee…`; `rc.local` 108 945 B `59a01fed…`.

## Ronda z (2026-12-21c): a rede a pedido -- `inet` no console/Shell, estado real
do icone NET (verde/vermelho) e o netinit que nunca fica em "A-LIGAR"

Detalhe, medicao e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.29.

- **O que estava mal** (medido no ensaio S43, QEMU com NIC e1000 e o perfil do
  HP EliteDesk 705 G1):
  1. o `bounded` do `/etc/girotron-netinit` usava `wait` + `$?`, mas no `ash`
     do MINIX o `wait "$pid"` **nao devolve o status** (`status=` vazio) -> o
     `return` ficava vazio, o ash respondia "Illegal number" e todos os drivers
     davam `exit=127` -> `PCI-INDISPONIVEL` mesmo com a placa certa;
  2. quando o `service -c up` ficava bloqueado no IPC do RS, o `wait` do
     `bounded` ficava para sempre: o estado ficava em **`A-LIGAR`** (o icone
     amarelo) e nada mais era publicado;
  3. o codigo `215` ("specified endpoint is not alive") era aceite como driver
     activo -- os drivers de rede do MINIX nao verificam o hardware no arranque
     (ficam em `netdriver_receive` a espera do `DL_CONF` do inet), logo o
     `service up` devolve 0 mesmo sem placa;
  4. com o driver errado o `ifconfig -I /dev/ip0` fica preso no ioctl e o laco
     do DHCP (15 x 3 s) segurava o VFS: o netinit nunca chegava a `SEM-IP`;
  5. o icone NET so' tinha cinza/amarelo (pelo `/var/run/girotron-inet.started`):
     **nunca ficava verde**;
  6. `inet`/`rede` no Shell caiam no `console_run` sem resposta.
- **Correccoes no `girotron-netinit.sh`**: `bounded` com o status escrito pelo
  filho num ficheiro (`/tmp/girotron-bounded.$$`) e polling com `kill` no fim
  do tecto (nunca `wait`); `try_driver()` (so' `0`/`16`; 215 e' falha e tenta o
  candidato seguinte); `net_console()` a ecoar `rede: ...` em `/dev/tty00`;
  `ifconfig -I /dev/ip0` em segundo plano (`sleep 2` + `kill -KILL`, 8
  tentativas); no ramo `SEM-IP` remove `girotron-inet.started` e derruba
  `inet`/driver com tecto de 2 s.
- **Correccoes no desktop**: icone NET com 4 estados (cinza/amarelo/**verde**
  quando `CONFIGURADO ... internet=internet`/vermelho nas falhas), estado lido
  no maximo 1x/s (3 s quando pronta) fora do ciclo; `inet`/`rede` no Shell
  (`shell_builtin_run`) com resposta imediata e legenda das cores;
  `net_activate` regista o pedido ignorado por lock.
- **Testes**: 67 OK no `test_girotron_eolita_ui.py` (classe nova
  `RedeAIconeEShell20261221`), 12 OK no `test_girotron_netinit.py`, 4 OK no
  `test_girotron_net_pci.py` (reescrito para o bloco `while read ... grep -qi`
  do script, ja' sem o `awk` que nunca casava) e o contrato do `down inet`
  actualizado no `test_girotron_uiG_regressions.py`. Suite: **241 de 243** (as
  2 falhas sao as conhecidas de `test_run_girotron_qemu_image`).
  `Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.
- **Ensaio S43**: `_tools/tmp-qemu-eolita-s43.sh` + `tmp-make-s43-netimg.py`
  (imagem de ensaio que corre o netinit real com `GIROTRON_NET_TEST=1` 10 s
  depois do desktop pronto, sem teclado). Serial validado:
  `rede: a ligar ...`, `rede: sem inventario PCI; a tentar os drivers`,
  `rede: driver rtl8169 activo`, `rede: inet ativo com rtl8169`.
  **Limitacao**: no QEMU o `/proc/pci` nao existe e o `procfs` nao monta
  (label `fs_16_29f` ausente do `/etc/system.conf`), e o driver `e1000` do
  MINIX nao fecha o DHCP com a NIC do QEMU -- falta validar no PC real o IP e o
  icone verde.
- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `fb52e1b6e7b6083f900ee69dc2ae844dff69d0a1b05d026e9cd4538d110409b1`;
  `usr/bin/girotron` 770 820 B `8bff2fd4...`; `BOOT` 101 740 B;
  `service/usbd` 197 418 B `69f1a7ee...`.

## Ronda z (2026-12-22): o `GET_CPUINFO` do `libsys` -- porque o `e1000`
morria (215) e o `rtl8169` nao respondia ao `DL_CONF`

Diario completo (com a tabela de ferramentas e todos os ensaios S44):
`_tools/S44-DIAGNOSTICO-REDE.md`. Detalhe/hashes em
`INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.30.

- **Sintoma de partida**: `rede`/`inet` no console e na Shell acaba sempre em
  `SEM-IP driver=rtl8169 modo=dhcp`; o icone NET nunca fica verde.
- **Ensaio (S44, imagem de ensaio, QEMU com o perfil do HP)**: o
  `service -c up /service/e1000 -args instance=0` respondia **215
  (`EDEADEPT`)**: o driver morria no `init`. O `RS` responde `EDEADEPT` quando
  o servico morre antes de completar o `init` (`manager.c`, ramo `RS_EXITING`).
- **Causa**: `minix/lib/libsys/arch/i386/tsc_util.c` usava
  `struct cpu_info cpu_info[CONFIG_MAX_CPUS]` com `CONFIG_MAX_CPUS = 1`
  (16 bytes) e `sys_getcpuinfo()` = `sys_getinfo(GET_CPUINFO, dst, 0, 0, 0)`
  (sem `val_len`). O kernel SMP (`CONFIG_MAX_CPUS = 4`) copia
  `sizeof(cpu_info)` = 4 x 16 = **64 bytes** -> 48 bytes escritos fora do
  buffer, na pilha do chamador.
  - `e1000`: `tsc_calibrate()` no `sef_cb_init_fresh()` -> morre no arranque;
  - `rtl8169` (o Ethernet do HP EliteDesk 705 G1): `micro_delay()` no caminho
    do `DL_CONF` (`mdio_read`/`mdio_write`/reset) -> pilha estragada -> o
    `DL_CONF` nunca e' respondido -> o `inet` espera para sempre;
  - `rtl8139` nao e' afetado (as chamadas a `micro_delay` estao comentadas).
- **Correccao**: buffer de 16 entradas no `tsc_util.c` + `val_len` explicito
  (`sys_getinfo(GET_CPUINFO, cpu_info, sizeof(cpu_info), 0, 0)`) e o mesmo no
  `minix/fs/procfs/cpuinfo.c`. Reconstrucao:
  `sh _tools/tmp-build-netdrv-fix.sh`. **O objdir real e'
  `/root/minix-src/obj`** (binarios em `/root/minix-src/obj/minix/...`); as
  pastas `obj/` dentro de cada pasta de codigo estao paradas em 9 de novembro
  -- usar essas foi o erro que fez o primeiro teste parecer "sem efeito".
- **Resultado (S44L/S44M)**: `service -c up /service/e1000` = 0 e o segundo
  `up` = 16 (o driver fica VIVO); `inet` sobe (0); `service -c up
  /service/pci` = 16 (o `pci` esta' vivo); `ifconfig -I /dev/ip0` responde
  `Host address not set`.
- **O que falta**: com o driver vivo (e1000 corrigido ou rtl8139) o
  `ioctl(NWIOGETHSTAT)` sobre `/dev/eth0` continua pendurado, ou seja o
  `DL_CONF` do `inet` nao fecha. O `dhcpd` so' escreve
  `Nothing more to do! Starting over...` porque o `opendev(FT_ETHERNET)` faz
  `ioctl(NWIOGETHSTAT)` com `alarm(1)` e desiste ("nao e' Ethernet"). A ordem
  (driver antes do inet ou inet antes do driver) nao muda nada. Proximo passo
  (S44N): `ethprobe` como **servico** (`/etc/system.conf.d/ethprobe` +
  `service -c up /usr/bin/ps -label ethprobe`, saida para
  `/tmp/ethprobe.log`) para ver se o `pci_init()`/`pci_first_dev()` do driver
  fica preso no servico `pci` ou se o bloqueio e' no `init_hw`.
- **Entregavel (reconstruida)**: `_tools/tmp-build-netdrv-fix.sh` ->
  `service/e1000` `79ae401a...` (62330 B) e `service/rtl8169`
  `78cbbecc...` (67564 B); `_tools/tmp-make-deliverable.sh` substitui-os na
  RAM-root; `_tools/Verify-GiroTron-Final-Image.sh
  downloads/girotron-15b-llama2-final-menu7-model.img` ->
  `VERIFICACAO: OK`; `_tools/tmp-suite.sh` -> 243 testes, 2 falhas (as duas
  conhecidas de `test_run_girotron_qemu_image`). Imagem
  `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `665c4bfe539eb905e913e7a8694bcc1d06d4db59a4e60b62a35f3bcf5ad1dcd9`.
- **Ensaio S44N** (ver §8.30 no INVENTARIO): `ethprobe` como servico
  (`/etc/system.conf.d/ps`, `service -c up /usr/bin/ps -args
  ETHPROBE_LOG=/tmp/ethprobe.log`) na imagem de ensaio.

## Ronda z (2026-12-22 noite): o `libsys.a` do DESTDIR -- a segunda causa do
`SEM-IP` (RESOLVIDO)

Diario: `_tools/S44-DIAGNOSTICO-REDE.md` §7; detalhe no INVENTARIO §8.30.

- **A imagem nao vem do `/root/minix-src`**: o objdir da imagem e'
  `/root/obj.i386-nonpae` (arvore `/root/minix-nonpae-fix-ps2`, `phys_bytes`
  de 32 bits). O VM da imagem le' `len` em `0x10(%ebx)`; o do minix-src em
  `0x14(%ebx)` (phys 64 bits desde 2026-12-04) -> `vm_map_phys` = EINVAL
  (-22) -> `panic("failed to map hardware registers from PCI")` (ciclo
  BOOT->DL_CONF->panic).
- O fix do GET_CPUINFO foi aplicado a' arvore da imagem
  (`_tools/tmp-patch-tscutil-nonpae.py`), mas o driver continuava a morrer:
  o trace 0xE9 (S44Z) mostrou `E1K getcpuinfo r=0` e a morte **antes** do
  `E1K announce`; o `objdump` ao binario mostrou o `tsc_calibrate` antigo
  (`sub $0x38,%esp`, `val_len=0`).
- **Causa**: `DESTDIR=/root/minix-src/obj/destdir.i386` (wrapper
  `nbmake-i386`) e o link usa `--sysroot=$DESTDIR -L $DESTDIR/usr/lib -lsys`;
  o `libsys.a` do destdir era de Dec 5 (antigo, 188268 B). O corrigido
  (188284 B, 19:49) ficava em `/root/obj.i386-nonpae/minix/lib/libsys/` e
  nunca entrava no link.
- **Correccao**: `_tools/tmp-s44ad-build.sh` (backup `libsys.a.s44ad-bak`,
  copia do `libsys.a` corrigido para o destdir, `rm` do binario e
  `nbmake-i386` em `e1000` e `rtl8169`).
- **S44AG (imagem de ensaio, QEMU NIC `e1000`)**: `service -c up
  /service/e1000` = **0**; `inet` = **0**; trace 0xE9 com `vm_map r=0` e
  **`DL_CONF ok`** + `msg 513/514/515`; `/tmp/s44.pcap` com DHCP
  Request/Reply (`10.0.2.2` -> `10.0.2.15`) e ARP `who-has 10.0.2.15` ->
  **o DHCP fechou** (fim do `SEM-IP`).
- **Entregavel**: `_tools/Make-Llama2Image.sh` passou a injetar
  `/root/obj.i386-nonpae/minix/drivers/net/{e1000,rtl8169}`; `service/e1000`
  `c9fd8c15a87deaa5471434a8a05538e94eed6395ab6424bc3642415b7ffede40`
  (62300 B), `service/rtl8169`
  `034bc940bce3726700bd3f286295b06e5d74bb96f3e30f01a7d086f405070758`
  (67468 B); imagem `downloads/girotron-15b-llama2-final-menu7-model.img`
  sha256 `deaf1ac0022f6ef0e1a2f3e56e07d1f5bebdd0e1b384a9c0c573c83b583899a3`
  (396 361 728 B); `Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`;
  `tmp-suite.sh` -> 243 testes, 2 falhas (as 2 conhecidas).
- **Regra nova**: alteracoes a `lib/libsys` so' chegam aos binarios depois de
  copiadas para `/root/minix-src/obj/destdir.i386/usr/lib/` (ou
  `nbmake-i386 install`). Os drivers da imagem tem de ser construidos com o
  objdir `/root/obj.i386-nonpae` (nunca `/root/minix-src/obj`).

## Ronda z (2026-12-23): S45 -- o "A-LIGAR" eterno e a escolha do driver sem prova

Diario em `_tools/S44-DIAGNOSTICO-REDE.md` §8; detalhe no INVENTARIO §8.31.

- **Queixa (operador, imagem entregavel)**: depois do fix do `libsys` (S44),
  `rede`/`inet` no console/Shell deixava o estado em "A ligar" em varias
  tentativas (sem `CONFIGURADO` nem `SEM-IP`).
- **Verificado** (com o Python do Windows, sobre a imagem entregavel):
  `etc/girotron-netinit` `fd4a7256...` (= o do repo), `rc.local` `59a01fed...`,
  `service/e1000` `c9fd8c15...`, `service/rtl8169` `034bc940...`, `inet.conf`
  de base `psip0`, PATH do `/etc/rc` com `/usr/bin`.
- **Causa**: sem `/proc/pci` o netinit tentava a lista cega (`rtl8169`
  primeiro) e aceitava o `0|16` do `service -c up` como driver activo -- mas os
  drivers de rede anunciam-se sem tocar no hardware (DL_CONF nunca fecha) ->
  num QEMU com `e1000` escolhia o `rtl8169` errado, o `ifconfig -I /dev/ip0`
  ficava preso no ioctl e o estado acabava em `SEM-IP driver=rtl8169` ao fim de
  ~1 min; nesse intervalo o lock (120 s no `net_activate`) ignorava todos os
  `rede` seguintes -> "A-LIGAR" eterno.
- **Correcao (`minix/releasetools/girotron-netinit.sh`)**: lock por PID
  (`/var/run/girotron-net.pid`; obsoleto se o PID ja' nao existe),
  `net_progress` (`A-LIGAR <passo>` no status e no serial),
  `inet_apontar` + `dl_conf_probe` + `derrubar_driver` (o driver so' e' aceite
  se o DL_CONF FECHAR) e o `try_driver` deixou de gravar o `.driver`.
- **Testes**: `_tools/tests/test_girotron_netinit.py` ganhou
  `test_stale_lock_with_dead_pid_is_removed` e `test_driver_needs_dl_conf_proof`.
- **Imagem entregavel**: `etc/girotron-netinit` 23 909 B sha
  `924caa619cb03711c7e1e13717a50a8e6dd363637f99be0fd0a1a45115075e96`; imagem
  sha256 `e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26`
  (396 361 728 B); backup da anterior em `downloads/*.img.s44bak`.
- **Validacao feita**: `bash -n`/`sh -n` = 0; testes de inspeccao do netinit OK
  (as falhas de execucao no Windows sao do `sh` do Git Bash com caminhos
  `C:\...` -- o ficheiro original falha exactamente o mesmo).
- **Bloqueio de ambiente**: o WSL deste PC avariou (`wsl.exe` 0xC0000409 em
  `ucrtbase.dll`, `bash.exe` 0xC0000005; sem admin para reiniciar o
  `LxssManager`). O QEMU 11.1 do Windows (sem WHPX) so' chega ao
  `VBE linear framebuffer` e fica num `micro_delay` do kernel.
- **Ensaios pendentes no WSL**: `_tools/tmp-s45-netdiag.py` ->
  `_tools/downloads/tmp-s45-netdiag.img` (corre o netinit a pedido, como o
  `rede` do console, e mostra o log no serial); depois `Verify-GiroTron-Final-Image.sh`
  com a imagem e `tmp-suite.sh`.
- **Pendentes do pedido do operador**: OHCI/PS2 instavel na opcao 3-OHCI e a
  "camada de blindagem" (lentidao ao montar particoes e ao activar a rede).

### Ronda z, 2.a parte: "blindagem USB" (blindar o pendrive, escolha do operador)

- **Definicao do operador**: nenhum varrimento nem espera por pendrive antes do
  desktop (reforcar a politica de 2026-12-12), porque era isso que atrasava a
  montagem das particoes.
- **O que faltava**: o worker USB do `girotron-15b-rc.local` (devmand + PCI +
  usbd) arrancava em paralelo com o `start_hdc_startup` logo apos o
  `girotron.desktop.ready`; o usbd enumerava o pendrive (~50 s/operacao no OHCI)
  enquanto o `at_wini`/`ahci` tomavam o disco (VFS = servidor unico).
- **Correcao**: gate no worker USB pelo veredicto final do HDC
  (`/var/run/girotron-hdc-boot.status`, tecto 90 s) antes do
  `ensuring USB device manager`; excecoes: `/etc/girotron-usb-io-test`,
  `girotron_boot_usb_probe=yes`, `girotron_hdc_raw_device=/dev/usb_diskN`.
  `auto-usb0` retirado do `case "$bootlog_hdc_device"` do worker do boot-log.
  Sem deadlock (o `start_hdc_startup` chama o `start_pci_service` por si).
- **Ficheiros**: `minix/releasetools/girotron-15b-rc.local` 111 078 B sha
  `8891ae96c8ce732a5e482de6ce7d4d184e0851ff7546f290dd2a27320b701e37`;
  `_tools/tests/test_girotron_blindagem_usb.py` (6 testes OK); imagem entregavel
  sha256 `e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26`
  (backup `.img.s45a-bak`); diario `USB-ERROS-E-RESOLUCOES.md` §48.
- **Validado no QEMU do Windows com `-smp 1`** (`_tools/Test-GiroTron-WinQemu.ps1`):
  serial `at_wini: ativo` -> `ahci ativo (SATA)` -> `drivers de disco ativos` ->
  `blindagem USB: usbd aguardou o disco 0s (HDC=indisponivel (worker exit 239))`
  -> `ensuring USB device manager is available` -> OHCI `teclado=1 rato=1` ->
  `kbdmux=presente mousemux=presente`; screendump = protetor de ecra' do GiroTron
  (desktop vivo). Evidencias: `_tools/tmp-s45/qwin-ser.txt`, `qwin.png`.
- **Novo metodo de validacao sem WSL**: o QEMU 11.1 do Windows so' arranca com
  **`-smp 1`** (com `-smp 4` ficava no VBE); ver
  `_tools/S44-DIAGNOSTICO-REDE.md` sec. 10.
- **Pendente**: OHCI/PS2 (opcao 3) — nao mexido; validar o netinit novo no QEMU
  (exige escrita no console/serial, p. ex. chardev socket).

## Ronda z (2026-12-23, S46): `SEM-IP driver=rtl8169` no HP -- o `-label` do driver

Diario em `_tools/S44-DIAGNOSTICO-REDE.md` §11.  Queixa do operador (imagem
`e3dabbb2`): `rede`/`inet` continua em `SEM-IP driver=rtl8169 modo=dhcp` no HP
(10ec:8168) e o sistema fica lento (mousemux/kbdmux).

- **Causa raiz** (codigo MINIX, `net/inet`): o `inet` le o `/etc/inet.conf`
  (`eth0 <driver> <instancia>`) e calcula `ec_label = "<driver>_<instancia>"`
  (`inet_config.c`: `sprintf(ecp->ec_label, "%s_%s", buf, word)`); so' manda o
  **DL_CONF** quando o DS anuncia um servico com esse label
  (`inet.c: ds_event -> eth_check_driver -> eth_restart`; `mnx_eth.c` compara
  `strcmp(ecp->ec_label, label)`).  O `girotron-netinit.sh` subia o driver
  **sem `-label`** (`service -c up /service/rtl8169 -args instance=0`), o que
  registava `drv.net.rtl8169` -- que nunca casa com `rtl8169_0`: o DL_CONF
  nunca era enviado, a placa nunca era tocada e o inet ficava sem endereco.
  O `/etc/usr/rc` do MINIX lanca os drivers exactamente com
  `-label <driver>_<instancia>` (`get_eth_labels` + `up $driver -label $label`).
- **Correcoes no netinit (S46)**:
  1. `try_driver`: `service -c up "/service/$cand" -label "${cand}_0" -args
     instance=0`; `service down "${net_driver}_0"` no `derrubar_driver` e no
     ramo `SEM-IP`;
  2. `dl_conf_probe`: sai o `ifconfig -I /dev/ip0` (nao prova nada: usa
     O_NONBLOCK/EAGAIN) e entra `/usr/bin/hostaddr -e -E /dev/eth0`
     (`NWIOGETHSTAT`, o mesmo ioctl do dhcpd; suspenso enquanto
     `EPF_GOT_ADDR = 0`), tecto 10 s;
  3. `dhcpd -d1` (o que o dhcpd faz fica no `/var/run/girotron-net.log`);
  4. no `SEM-IP` o dhcpd e' morto (sem DL_CONF ficava em loop infinito a
     competir com o VFS/RS -- suspeito da lentidao).
- **Ensaio QEMU Windows (`-smp 1`, NIC e1000, `_tools/tmp-s45-netdiag.py`)**:
  `DL_CONF: hostaddr respondeu (52:54:00:12:34:56)`, `driver=e1000 VALIDADO
  (DL_CONF ok)`, `dhcpd -d1` -> `/dev/eth0: Broadcast DHCP DISCOVER` x3;
  `net.pcap`: DISCOVER + **OFFER (10.0.2.15)** com xid/chaddr/checksums
  validos.  **Em aberto**: o dhcpd nao aceita o OFFER (nao ha `Got a DHCP
  OFFER`/REQUEST) -- ver a sonda do HP depois de `rede` (o log do netinit
  agora mostra o dhcpd).
- **Bug do script de ensaio**: `Path.write_text` no Windows escrevia CRLF no
  `rc-s45.local`; o `/bin/sh` do MINIX nao tolera `\r` (imagem sem serial,
  ecra' preto).  Passou a `write_bytes`.  O ensaio tambem passou a esperar
  60 s depois do `desktop.ready` (correr o netinit durante o rc.local prendia
  os dois no RS).
- **Testes**: 26 OK no WSL (`test_girotron_netinit` + `test_girotron_net_pci` +
  `test_girotron_blindagem_usb`); 2 testes novos
  (`test_dl_conf_proof_uses_hostaddr_ethstat`,
  `test_dhcpd_debug_and_stop_on_sem_ip`).
- **Entregavel**: `etc/girotron-netinit` 27 747 B sha
  `c30f147f99ecaf1d9cd97b286b112e5931d6b81d0ceebc53fc5a73701e2e7a82`; imagem
  sha256 `983589c336cc4c6374bcf84bc4f291de0c58b8de8959693b79ad29cb09294c92`
  (396 361 728 B); backup `.img.s46-bak` (`e3dabbb2...`);
  `Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`; rebuild por
  `_tools/tmp-s46-netinit-img.py`.
- **Proximo passo (depende do operador)**: correr `rede`/`inet` no HP e tirar a
  sonda (F11) — `/var/run/girotron-net.log` passa a ter a validacao do driver
  (`DL_CONF: hostaddr respondeu (<MAC>)`) e o dhcpd com `-d1`.  Com esse log
  percebe-se se o OFFER chega ao dhcpd (RX do rtl8169) ou se falta algo.

## Ronda aa S47 (2026-12-24): a sonda do HP com o S46 e o que o `-c` do `service` e'

**A sonda do HP (01:03, imagem `983589c3`)** trouxe `SEM-DRIVER` (no S45 era
`SEM-IP driver=rtl8169`) e, no `/var/run/girotron-net.log` (664 B, o log
inteiro):

```
a testar /service/rtl8169
a testar /service/e1000
driver e1000: exit=1
...
driver rtl8139: exit=1
...
driver virtio_net: exit=22
...
SEM-DRIVER: sem inventario PCI (procfs nao montado); a lista cega nao validou nenhum driver
```

- o **rtl8169 nao deixou uma linha** entre `a testar` e o candidato seguinte;
- `e1000`/`rtl8139` = `exit=1` e `virtio_net` = `exit=22`, **sem mensagem** —
  o `bounded 4 ... >/dev/null 2>&1` mandava a saida do `service` (e a sua)
  para o lixo.

**O que se apurou no MINIX** (`servers/rs`, `commands/service`, copias em
`_tools/tmp-s46/`):

- `-c` = **`RSS_COPY`**: `edit_slot()` -> `read_exec(rp)` (o RS le o binario
  inteiro pelo VFS).  O `/etc/usr/rc` **nao** usa `-c` nos drivers de rede:
  `up $driver -label $label -args "instance=N" -period 5HZ`;
- `publish_service()`: com `pci_acl` (linhas `pci device VVVV:DDDD;` de
  `/etc/system.conf.d/<nome>`), se `pci_set_acl()` falhar o RS **mata** o
  servico e devolve o erro -> e' o `exit=1`/`exit=22` das placas ausentes
  (normal);
- `do_up()` espera o pronto com `RS_LATEREPLY` (`service` bloqueia ate' o
  driver se anunciar); label repetido = EBUSY (16); slots cheios = ENOMEM.

**Correcoes (netinit S47, 30 885 B sha `38a7b85e...`)**: `up` do driver sem
`-c` e com `-period 5HZ`; a saida do `service` em `/tmp/girotron-service.$$`
com 3 linhas no log (`service(<cand>) disse:`); `echo "up <cand>: ..."` antes e
`echo "driver <cand>: exit=<n>"` depois (nenhum caminho mudo); tecto do `up`
4 s -> 12 s; **124 nao descarta o candidato** (o DL_CONF decide); falha rapida
repete com `-c`; prova do DL_CONF 10 s -> 15 s.

**Ensaios no QEMU do Windows (`-smp 1`, NIC e1000)**: o netinit S47 valida o
e1000 sem `-c` (rtl8169 rejeitado como deve) mas o dhcpd continua a **nao
receber o OFFER**: `_tools/tmp-s47-pcap.py` confirma 3 DISCOVER e 3 OFFER
(`10.0.2.15`) com IP e UDP checksums **validos**; o ensaio "direto"
(`_tools/tmp-s47-dhcp-direct.py`, sem netinit) da' o mesmo -> nao e' o polling
do `ifconfig -I /dev/ip0`.  No S44AG o DHCP fechou neste driver/kernel, mas no
QEMU do **WSL** com `-smp 4`; o suspeito e' a entrega das interrupcoes do
e1000 com `-smp 1`.  `ping` nao existe nesta imagem.

**Entregavel**: imagem sha256
`f5025c7406f879bcc95c93e74f71409fe1117bae279b5e180305b5baececa42a` (backup
`.img.s47-bak` = `983589c3...`), rebuild por `_tools/tmp-s47-netinit-img.py`,
`Verify-GiroTron-Final-Image.sh <img>` = OK, 27 testes OK.  **Proximo passo**:
o operador grava esta imagem, corre `rede`/`inet` e tira a sonda (F11) — o log
passa a mostrar o que o `service`/RS disse do rtl8169 (`service(rtl8169)
disse:`) e se o `up` estourou o tecto; o diario completo esta' em
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 12.


---

## S48 (2026-12-24) -- o `exit()` dos drivers que o kernel NEGA, o canal
## `/var/log/messages` e o BAR do Realtek 8168

**A descoberta (ensaio S48, QEMU do Windows `-smp 1`, NIC e1000)**:
`/var/log/messages` mostrou, 3 s depois do DL_CONF do e1000,
`SYSTEM: denied request 53 from 163952.` -- **pedido 53 = `SYS_EXIT`**
(`KERNEL_CALL + 53`).  Quem chama e' `libsys/sef.c: sef_exit()` (o `_exit`
dos servicos SEF): `sys_exit()` negado -> imprime `Warning: system service N
couldn't exit` -> **`for(;;) { }` a queimar CPU na prioridade do driver**.
O `service down` do RS (`stop_service` -> SIGTERM) manda o driver para o
`sef_cb_signal_handler` -> `exit()` -> este buraco; o RS so' o mata ~2 s
depois (`rs/request.c`: `r_stop_tm > 2*RS_DELTA_T` -> `crash_service` ->
SIGKILL).  E o `sys_exit` **nunca** pode ser permitido num driver de rede:
`commands/service/parse.c` (`system_tab[]`) **nao tem `EXIT`** (nem um
`system EXIT;` no .conf o ligava) -- defeito do upstream MINIX.  E' esta a
explicacao da queixa "depois do rede o teclado e o rato ficam instaveis":
cada candidato derrubado custa ~2 s de busy-loop, e no HP o netinit derruba
3-4 candidatos.  Segundo achado: o **`printf` dos drivers chega ao
`/var/log/messages`** (etiqueta "minix kernel"): era o canal que faltava para
"ver" o rtl8169 no HP.

**Driver `rtl8169` (`_tools/tmp-s48-rtl8169-patch.py`, compilado no WSL
non-PAE, `service/rtl8169` 70 966 B sha `1601541d...`)**:
(1) diagnostico SEMPRE activo (vid/did/slot, bar0/bar1/irq, modo I/O ou MMIO,
modelo, TCR, MAC, `DL_CONF recebido`, `sem placa (re_seen=0) -> ENXIO`,
`init_hw concluido`); (2) **BAR0/BAR1 em I/O ou MMIO** -- o original fazia
`bar = pci_attr_r32(devind, PCI_BAR) & 0xffffffe0; if (bar < 0x400) panic()`
(assumia BAR0 de portas de I/O; num 8168 o BAR0 pode ser memoria) -- agora
BAR0 bit0=1 -> I/O, BAR0 != 0 -> `vm_map_phys` + ponteiro, BAR0 == 0 ->
BAR1; `port_t` -> `u32_t` (um BAR MMIO nao cabe em 16 bits); (3) SIGTERM sem
`exit()` (reinicia a placa e volta; o RS mata com SIGKILL) -- acaba o
busy-loop.

**netinit S48 (`etc/girotron-netinit` 33 467 B sha `0688a286...`)**:
`mensagens_rede()` (tail+sed do `/var/log/messages`: rtl8169/rtl8139/e1000/
virtio/`denied request`/`couldn't exit`/`RS:`/panic), o `derrubar_driver`
mostra o exit do `service down <driver>_0` e essas mensagens, e o log acaba
com **`RESUMO: rtl8169=nao(up=0) e1000=OK`** + mensagens (a sonda so' mostra
os ultimos 1536 bytes do log, logo o veredicto tem de estar no FIM).

**Entregavel**: imagem sha256
`83d8586bac51b1691a43d1d1fab59198a4141f107c577c337672863fc35d571a` (backup
`.img.s48-bak` = `f5025c74...`), rebuild por `_tools/tmp-s48-img.py`,
`Verify-GiroTron-Final-Image.sh <img>` = OK, **28 testes OK** (novo:
`test_s48_driver_messages_and_candidate_summary`).  Diario completo:
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 13.

**Proximo passo (operador)**: gravar esta imagem, correr `rede`/`inet` no HP e
tirar a sonda (F11).  Na sonda passam a aparecer as linhas
`rtl8169: ... bar0=0x... bar1=0x... irq=...`, `registos em MMIO/I/O ...` (ou
`sem placa ... -> DL_CONF ENXIO`) e uma linha `RESUMO:` no fim do
`girotron-net.log`: com isso se' sabe se o 8168 do HP e' encontrado pelo PCI,
em que BAR, e se o DL_CONF fecha.  No laboratorio continua em aberto o OFFER
do DHCP que o dhcpd nao recebe no QEMU do Windows com `-smp 1`.

**Ensaio S48b (QEMU do Windows, `-smp 1`, NIC e1000, `_tools/tmp-s48/run-diag2.ps1`,
serial em `_tools/tmp-s48/qwin-diag2b/ser.txt`)**: o netinit S48 mostra no
proprio log o que o driver disse --
`mensagens depois de derrubar rtl8169:` / `Dec 24 17:53:33 minix kernel:
rtl8169: DL_CONF recebido` / `rtl8169#0: sem placa (re_seen=0) -> DL_CONF
ENXIO` -- e termina com `RESUMO: rtl8169=nao(up=0) e1000=OK`; o e1000 e'
validado (`hostaddr respondeu (52:54:00:12:34:56)`), o `derrubar rtl8169:
service down rtl8169_0 exit=0` aparece no log, o `devmand` fica
`EXECUTANDO pid=62` antes e depois, e o `SYSTEM: denied request 53` continua
a aparecer **uma vez, 2 s depois do `service down` e de outro processo (slot
65)** -- o rtl8169 novo ja' nao chama `exit()`: falta identificar qual outro
servico SEF do caminho ainda cai no `sef_exit()` (ver
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 13.5; o `inet` nao tem handler de
SIGTERM -- o handler por omissao e' `sef_cb_signal_handler_null`).  O DHCP no
laboratorio continua em aberto (3 DISCOVER, sem OFFER aceite).

---

## S49 (2026-12-24) -- a hipotese do `EXIT` caiu, e o `RCTL.BAM` do e1000
## (o OFFER do DHCP que o dhcpd nunca via -- DHCP FECHOU no laboratorio)

**A hipotese do S48 estava ERRADA**: `SYS_BASIC_CALLS`
(`include/minix/com.h`) **ja' inclui `SYS_EXIT`**, o `service` poe
`RSS_VM_BASIC_CALLS | RSS_SYS_BASIC_CALLS` por omissao e o RS junta as basic
calls a mascara de todo o servico dinamico (`rs/manager.c: edit_slot` ->
`fill_call_mask(basic_kc, ...)`); uma lista `system UMAP IRQCTL DEVIO` nao as
tira (so' `system NONE`).  O `system_tab[]` de `commands/service/parse.c` nao
ter `EXIT` e' cosmetico.  Os scripts `_tools/tmp-s49-service-exit-patch.py` /
`tmp-s49-conf.py` (reconstruir `/bin/service` + `system EXIT;` nos .conf)
foram feitos e **postos de parte** -- a imagem entregavel nao os leva.

**Ensaio passo-a-passo** (`_tools/tmp-s49-netdiag.py`, `etc/s49-diag`,
`_tools/tmp-s49/run-diag3.ps1`): `service down rtl8169_0` ja' NAO gera
`denied request 53` (o S48 resolveu); `service down inet`/`e1000_0` dao rc=3
(ESRCH -- o ramo SEM-IP do netinit ja' os tinha derrubado); o `dhcpd -d2`
**nao recebia pacote nenhum**.  O `/var/log/messages` do ensaio esta' poluido
por `USB transfer failed`/`USBD: URB non-control transfer, failed` (usb_mouse
do QEMU, ~1/s).

**A causa do OFFER (dhcpd)**: o `e1000.c` so' ligava
`E1000_REG_RCTL_MPE`; **`E1000_REG_RCTL_BAM` (bit 15, aceitar broadcast)
esta' definido em `e1000_reg.h` mas nunca era ligado** -- e o DHCP responde
ao DISCOVER com um broadcast (`255.255.255.255:68`): a placa filtra-o antes
do anel de RX (o pcap do QEMU le' antes do filtro -> mostrava 3 OFFER com
checksums validos).  Os drivers Realtek **ligam** `RL_RCR_AB` (`rtl8169.c`
`rl_rec_mode`, `rtl8139.c`) -- por isso o mesmo kernel/dhcpd fechava o DHCP
com o rtl8139 (S44AG) e nao com o e1000.  Correcao em
`_tools/tmp-s49-e1000-bam-patch.py`:
`e1000_reg_set(e, E1000_REG_RCTL, E1000_REG_RCTL_MPE | E1000_REG_RCTL_BAM)`.
**O rtl8169 do HP ja' aceita broadcast** (esta correcao e' so' para o
laboratorio).

**Ensaio S49b (QEMU do Windows `-smp 1`, e1000, `_tools/tmp-s49/qwin-diag4`)**:
`Got a DHCP OFFER from 10.0.2.2` -> `DHCP ACK` -> `Address set to
10.0.2.15/24` -> `estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`
(o `internet=nao` e' so' a prova de conectividade: `ping` nao existe nesta
imagem).  **O DHCP fecha no laboratorio.**

**O `denied request 53` que sobra** (1 por netinit, 2 s): neste ensaio
aconteceu **12 s depois do ENXIO do rtl8169, ainda dentro da janela do
`hostaddr`**, antes de qualquer `service down` -> nao e' dos `down`s; e' o
`inet` (ou um servico dele) a reagir ao DL_CONF falhado.  Em aberto (nao
muda o resultado).

**Entregavel S49**: imagem sha256
`8f59b0b244dbf18662bb059468fde19559bc1d037fb53490c47d165b15af8cc5` (backup
`.img.s49-bak` = `83d8586b...`), `service/e1000` 62 300 B sha
`f8698596a3fec60f2d909e341ddca385eef731155c5899f8b851e41b68c1c679`,
rebuild `_tools/tmp-s49-img.py`, `Verify-GiroTron-Final-Image.sh <img>` = OK,
28 testes OK (o netinit/rtl8169 sao os do S48).  Diario:
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 14.

---

## S50 (2026-12-24) -- a sonda do HP com o S49: o `inet` que nao subia
## (`stat` -> EINVAL do VFS), o `bounded` sem status e os drivers que ainda
## chamavam `exit()` no SIGTERM

**As duas sondas** (`x:/sonda.md` 18:44:53 antes do `rede`, `x:/sonda-1.md`
18:46:41): depois do `rede` o `net` fica `A-LIGAR driver virtio_net (4/4)`,
o `devmand` **desaparece do `procs`** (morreu 18:45:35, o mesmo EINVAL a
impedir-lhe o `open("/sys/events")` e o `sh` a `stat(".")`), o `vigia` passa
de `loop_max=266 loop_lentas=0` para `loop_max=3066 loop_lentas=6` e o
`/var/log/messages` ganha 5 `SYSTEM: denied request 53`.

**A causa do `inet`**: no `girotron-net.log` (o inteiro tem 3451 B, a sonda
mostra 1536) esta':
`/service/inet: Invalid argument` -> `/bin/service: couldn't get stat
binary` -> `/etc/girotron-netinit: cannot create /tmp/girotron-bounded.864:
error 22` -> `comando: /bin/service -c up /service/inet -dev /dev/ip tempo
esgotado (8s)` -> `INET-FALHOU` -> `DRIVER-FALHOU driver=rtl8139 (DL_CONF
nao fechou)`.  E' o `stat("/service/inet")` do proprio `service`
(`commands/service/service.c:270`) a receber **EINVAL** do VFS:
`servers/vfs/utility.c: fetch_name()` converte qualquer falha do
`sys_datacopy_wrapper()` (copia do caminho do chamador para o VFS) em EINVAL
(cadeia: VFS -> VM `vm_vfs_procctl_handlemem` ->
`servers/vm/pagefaults.c: handle_memory_step`).  O mesmo EINVAL apanhou o
subshell do `bounded` (nao criou o ficheiro do status -> 8 s de tecto e
SIGKILL a um pid ja' morto).  Como o `inet` nao subia, o `dl_conf_probe`
nunca corria e o log culpava o driver.

**S50 (so' o que muda)**:

1. **drivers** (`_tools/tmp-s50-drivers-patch.py`, GT-S50, WSL non-PAE):
   `e1000.c` (`e1000_stop`), `rtl8139.c` e `virtio_net.c` deixam de chamar
   `exit()` no SIGTERM (igual ao `rtl8169` do S48) -- cada derrube era um
   `denied request 53` + `for(;;)` 2 s na prioridade do driver, que e' o
   `loop_max=3066` da sonda-1.  `service/e1000` 62 300 B sha `b18d7743...`
   (o BAM do S49 mantem-se), `service/rtl8139` 68 348 B sha `b274512b...`,
   `service/virtio_net` 66 794 B sha `167af229...`;
2. **netinit** (`_tools/tmp-s50-netinit-patch.py`; `etc/girotron-netinit`
   36 846 B sha `4324de91...`):
   - `inet_apontar`: `bounded 8 /bin/service up /service/inet -dev /dev/ip`
     **sem `-c`** (RSS_COPY: o RS lia os 464 KB do inet pelo VFS) e ate' **3
     tentativas** de 1 s (`INET-TENTATIVA n/3 falhou (exit=N)`), 0/16 =
     sucesso, `inet ativo com <drv> (tentativa N)`;
   - `bounded`: `kill -0` no filho -> sai com **125** (`terminou sem status
     (VFS EINVAL?); sem esperar o tecto`) em vez de esperar os `limit` s; o
     125 nao dispara a 2.a tentativa com `-c`;
   - `tentar_candidato` + `candidato_com_repeticao`: veredicto
     **`nao(<passo>=<exit>)`** (`up`/`inet`/`dl`) e, se falhou o `inet`,
     repete o **mesmo** candidato uma vez.

**Entregavel S50**: imagem sha256
`6d660e025827060b1f20aa7232e5f8eb1eb83a30a549594f79e192197fd6dd72`
(396 361 728 B; backup `.img.s50-bak` = `8f59b0b2...` do S49), rebuild
`_tools/tmp-s50-img.py`, `Verify-GiroTron-Final-Image.sh <img>` = OK,
**31 testes OK** no WSL (3 novos do S50 em `test_girotron_netinit.py`).

**Ensaio S50 (QEMU do Windows, `-smp 1`, NIC e1000, `_tools/tmp-s50/run-qemu.ps1`,
serial em `_tools/tmp-s50/qwin-s50/ser.txt`)**: `comando: /bin/service up
/service/inet -dev /dev/ip exit=0` -> `inet ativo com rtl8169 (tentativa 1)`
-> `DRIVER-FALHOU driver=rtl8169 (dl falhou, exit=0)` -> `RESUMO:
rtl8169=nao(dl=0) e1000=OK` -> OFFER/ACK -> `Address set to 10.0.2.15/24` ->
`estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`.  O `denied
request 53` que sobra (1 por netinit, dentro da janela do `hostaddr`)
mantem-se: e' o `inet` a reagir ao DL_CONF falhado, nao os drivers.

**Simulacao do EINVAL do HP** (`_tools/tmp-s50/gen-sim.py`, `sim.sh`): o
`inet_apontar` real contra um `service` falso que falha com exit=22 nas duas
primeiras chamadas ->
`INET-TENTATIVA 1/3 falhou (exit=22) com e1000` / `2/3` /
`inet ativo com e1000 (tentativa 3)` e `RESULT=0`.

**Proximo passo (operador)**: gravar esta imagem e correr `rede`/`inet` no
HP.  A sonda deve mostrar `inet ativo com rtl8169 (tentativa N)`, o `DL_CONF`
a fechar (linhas do rtl8169: `bar0=... bar1=... irq=...`, `registos em
I/O|MMIO`) e `CONFIGURADO ...`; se o `inet` falhar as 3 tentativas o log dira'
`nao(inet=22)` e **ja' nao culpa o driver**.  Diario completo:
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 15.

---

## S51 (2026-12-25) -- `devmand` reposto pelo netinit + `inet` sem `sef_exit`
## no SIGTERM (os dois pontos abertos do S50)

**O que se fez** (opcao A escolhida pelo operador):

1. **`devmand`**: NAO e' um `service` -- e' o `rc.local:1254` que lanca
   `/bin/sh /etc/girotron-devmand-run &` (supervisor que faz `wait`, escreve
   `/var/run/girotron-devmand.status` e sai).  No HP morreu as 18:45:35 com
   `could not open event file /sys/events` e ninguem o repunha.  O netinit
   ganhou `repor_devmand()` (`_tools/tmp-s51-netinit-patch.py`, GT-S51):
   `devmand vivo (pid=N)` / `devmand morto ... a repor (1 tentativa)` /
   `devmand reposto (pid=N)` / `devmand NAO reposto` / `reposicao adiada`
   (se `/sys/events` ilegivel, nao tenta).
2. **`inet`**: e' SEF e nao instalava handler de sinal -- o SIGTERM do
   `service down inet` caia em `sef_exit(1)` -> `sys_exit` negado -> 53 +
   `for(;;)`.  Agora `sef_setcb_signal_handler(inet_cb_signal_handler)` so'
   registra e volta (`_tools/tmp-s51-inet-patch.py`; rebuild no WSL em
   `net/inet`; objdir `/root/obj.i386-nonpae/minix/net/inet/inet`).

**Entregavel**: `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
sha256 `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`
(396 361 728 B; backup `.img.s51-bak` = `6d660e02...` do S50), rebuild
`_tools/tmp-s51-img.py`; `etc/girotron-netinit` 38 992 B `611142f5...`;
`service/inet` 463 804 B `7ddca08b...`.  `Verify-GiroTron-Final-Image.sh` =
OK, **123 testes OK** no WSL (4 novos do S51), laboratorio
`_tools/tmp-s51/qwin-s51/ser.txt` (`devmand vivo (pid=62)` + DHCP +
`CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`), desktop em
`_tools/tmp-s51/qwin-boot/shot.png`.

**S52 (tentado e RECUSADO)**: dar `system EXIT;` aos `.conf` da rede e pôr
na imagem o `/bin/service` reconstruido (o da imagem nao conhecia o nome:
`ignoring unknown call 'EXIT'`).  O ensaio
(`_tools/tmp-s52/qwin-s52b/ser.txt`) mostrou os avisos desaparecidos e o
**`denied request 53` ainda la'** (`from 163890`) -> a mascara destes cinco
servicos nao era a causa.  A entregavel foi **revertida para S51**.

**Fica em aberto (1 ponto)**: 1 `denied request 53` por `rede`, sempre dentro
do `derrubar_driver()` do candidato que falha (o rtl8169 no laboratorio; no HP
o mesmo caminho).  Candidatos ja' excluidos: `exit()` dos drivers (S48/S50),
SIGTERM do inet (S51), mascara EXIT (S52).  Para o apanhar: ler
`/proc/<pid>/psinfo` (procfs imprime `p_endpoint`, `fs/procfs/pid.c:99`)
enquanto o `rede` corre, ou -- mais simples -- uma linha no kernel
(`kernel/system.c:112`) a imprimir tambem `caller->p_name`.

---

## S53 (2026-12-25) -- a linha no kernel para apanhar o `denied request 53`:
## escrita e BLOQUEADA (o kernel nao se constroi nesta arvore)

- Preparado `_tools/tmp-s53-kernel-patch.py` (GT-S53, `kernel/system.c`):
  `printf("SYSTEM: denied request %d from %d (%s, p_nr %d).\n", ...,
  caller->p_name, caller->p_nr)`.  So' para imagem de ensaio.
- **Bloqueio (pre-existente)**: `nbmake-i386` em `minix/kernel` falha em
  `arch/i386/arch_system.c` (`'FPU_XSAVE_SIZE' undeclared`, sysroot
  `destdir.i386/usr/include/machine/fpu.h` mais velho que a arvore; com
  `CPPFLAGS=-I/tmp/kinc` passa) e depois em `system/do_sigsend.c`
  (`'struct sigcontext' has no member named 'sc_fpu_xsave_ext'` -- simbolo
  inexistente em qualquer header da arvore non-PAE).  Endireitar = sincronizar
  headers/arvore, nao e' uma linha.
- O kernel do WSL (`/root/obj.i386-nonpae/minix/kernel/kernel`, 266 102 B,
  `strip` = 215 408 B) difere do do ISO (215 320 B, `01b6a9a6...`), logo
  mesmo compilado teria de ser validado.
- **Proximo (se se quiser continuar)**: ensaio sem kernel -- subir o procfs
  (`service up /service/procfs` + `mount -t procfs none /proc`), laco em fundo
  a copiar `/proc/*/psinfo` a cada segundo durante o `rede`, e casar o
  endpoint do `denied` (`163890` no ultimo ensaio) com o nome
  (`fs/procfs/pid.c:99`: versao, tipo, **endpoint**, **nome**, ...).
- Entregavel inalterada: S51 `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`.


---

## S53b-S53d (2026-12-25) -- o `denied request 53` medido (QEMU): e' o `inet` no `panic`/`assert` do DL_CONF em limbo

- O **procfs nao serve** para isto: `/service/procfs` morre ao arrancar
  (`init_tree() != OK`, `fs/procfs/main.c`), o RS devolve 215 e o
  `mount -t procfs` falha. Mas o `printf` do kernel **chega ao syslog**.
- **S53c**: a contagem de `denied request 53` no `/var/log/messages` ja' e' 1
  **antes** de `service down inet` -> nao e' o `derrubar_driver`.
- **S53d** (sem netinit, sem matar ninguem): so' o driver rtl8169 -> 0
  denials; com `inet` + `hostaddr` pendurado no `NWIOGETHSTAT` -> `denied`
  passa a 1 ~20 s depois do `DL_CONF ENXIO`. Nao e' o `kill` do `hostaddr`.
- Caminhos: `net/inet/generic/eth.c:1095` (`ip_panic("too many restarts")`) e
  `net/inet/mnx_eth.c:310` (`assert(EPF_GOT_ADDR)`), ambos -> `panic` ->
  `_exit(1)` -> `sef_exit` -> `sys_exit` -> NEGADO (o `priv` do `inet` neste
  caminho nao tem a bit do `SYS_EXIT`; so' o `init` tem `system NONE;` e
  `USER_PRIV_ID = static_priv_id(INIT_PROC_NR)`).
- **Proximo (S54, precisa de confirmacao: e' codigo upstream do `inet`)**:
  - `mnx_eth.c:310`: so' chamar `eth_restart_ioctl()` se `EPF_GOT_ADDR`;
  - `generic/eth.c:1095`: sem `ip_panic`, so' um aviso;
  - reconstruir `inet`, meter no `/service/inet` da entregavel, repetir o ensaio
    S53d (tem de dar `denied=0`) e o netinit completo na QEMU.
- Ensaios e saidas: `_tools/tmp-s53*/`, `_tools/tmp-s53/qwin-s53*/ser.txt`.
  Entregavel inalterada: S51 `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`.


---

## S54F (2026-12-25) -- `SYSTEM: denied request 53` RESOLVIDO (1 linha no `/etc/system.conf`)

- Culpado (medido, S53b-S54e): o **filho da sonda de volumes do desktop**
  (`minix/commands/girotron/girotron_desktop.c`: `eolite_diag_start()` ->
  `fork()` -> `eolite_diag_child()` -> `_exit(0)`), que herda o `priv` do
  `init` (`USER_PRIV_ID`) porque o `/usr/bin/girotron` e' arrancado pelo
  `rc.local` e liga o `libsys` (`_exit` = `sef_exit`).  O `service init` do
  `/etc/system.conf` tinha `system NONE;` -> mascara de kernel calls 0 ->
  `sys_exit` NEGADO -> `denied 53` + `for(;;)`.
- **Correccao**: `service init`: `system NONE;` -> `system BASIC;`
  (`_tools/tmp-s54f-conf-fix.py`, GT-S54F).  Sem codigo novo.
- Verificado em QEMU: ensaio controlado `denied=0` em t1..t20
  (`tmp-s53/qwin-s54f/ser.txt`) e netinit completo pela lista cega com 0
  denials e `CONFIGURADO ip=10.0.2.15 driver=e1000`
  (`tmp-s53/qwin-s54fnet/ser.txt`).
- **Entregavel S54F**: sha256
  `75d63ed59f2031fa35f89d77106d601c2f8f981cdf6b2e925ac7a396bf1b8e7b`
  (S51 em `.img.s53-bak`).  `inet`/`rtl8169` inalterados (o GT-S54 do `inet`
  foi tentado e revertido: `service/inet` volta a `7ddca08b...`).
- Regra nova: nao tirar o `system BASIC;` do `service init`; o `system NONE;`
  atinge toda a arvore do `init` (sh, rc.local, desktop e filhos, devmand).
- Suite (`_tools/tmp-suite.sh`): **262 testes, 2 falhas** -- as duas em
  `test_run_girotron_qemu_image.GiroTronQemuControllerTests`
  (`resolve_boot_menu_keys` espera "6,enter" e o runner da'
  "spc,sleep:2,6,sleep:1,enter"): **pre-existentes**, nada tem a ver com o
  S54F (nao se tocou no runner nem nesses testes).


---

## S55 (2026-12-25) -- sequencia que inicia a interface no HP + o culpado da lentidao (so' documentacao)

- **Nada alterado** (codigo, binarios e imagem): entregavel continua a S54F
  (`75d63ed59f2031fa35f89d77106d601c2f8f981cdf6b2e925ac7a396bf1b8e7b`).
- **Sequencia validada no HP EliteDesk 705 G1 (BIOS 2014, Radeon R7)**:
  1. BOOT (menu 1..7; opcao 1 = `vesa 1024x768x32` +
     `girotron_usb_controller=ehci+ohci`; a regra de `erros encontrados.md`
     diz `ohci` sem `girotron_usb_legacy` na entrada 1 -- divergencia
     registada, confirmar no `BOOT` da imagem);
  2. kernel MINIX non-PAE SMP -> `init` (`/etc/system.conf`, `service init`
     com `system BASIC;  # GT-S54F`);
  3. `/usr/etc/rc.local start|autoboot` (imagem: 111 078 B,
     sha256 `8891ae96...`, o do repositorio): `rc.local started` ->
     `girotron_prepare_dev_nodes` (MAKEDEV `c0d0..c0d3`, `audio`, `mixer`) ->
     `girotron_boot_usb_probe=no` -> rede fora do arranque -> `launch_desktop &`
     (`/service/fb -dev /dev/fb0`, handoff VBE, `/usr/bin/girotron --desktop`;
     em paralelo espera de `/var/run/girotron.desktop.ready` e so' depois
     `/service/input -dev /dev/kbdmux` + `/service/pckbd`) ->
     `(start_hdc_startup) &` (devmand -> PCI -> `at_wini`/`ahci` donos do
     `/dev/c0d0`; `girotron_hdc` nao arranca no boot) -> USB aguardando
     solicitacao no desktop;
  4. desktop: primeiro frame -> `publish_desktop_ready()` ->
     `/var/run/girotron.desktop.ready` + `GiroTron Desktop: pronto em WxH` ->
     filho de entrada reabre `/dev/kbdmux`+`/dev/mousemux` -> lista MINIX
     (RAM-disk, /desktop) sem abrir dispositivos -> `eolite_boot_scan_poll()`
     espera entrada viva (ou 90 s) + veredicto do rc (tecto 180 s) -> sonda
     (filho, `alarm(20)`, so' nomes) -> `_exit(0)`.
- **Responsavel pela lentidao a montar e pela instabilidade do teclado/rato**:
  o **filho da sonda de volumes do desktop** (`eolite_diag_child()`, o mesmo do
  `denied request 53` de S54F).  VFS = servidor unico; `opendir("/dev")` (551
  nos) + `open`/`gfat_mount`/`gntfs_mount`/`volume_info` por `cNdMpK` punha o
  framebuffer e os ficheiros do desktop em fila; nas imagens antigas 45 x 20 s =
  15 min de rondas -> interface congelada apos 12-15 frames, ciclo a 1 Hz
  (`iteracoes/s=1`, `loop_lentas=4`) e teclado/rato mortos no HP.
- **Sonda mantida** (pedido: apenas documentar): e' a unica origem dos `src|`
  do painel «Unidades» do Eolita.  Opcoes de remocao registadas em
  `_tools/S44-DIAGNOSTICO-REDE.md` sec. 21.


---

## S56 (2026-12-25) -- HP sem internet: o `rtl8169=nao(dl=0)` sem uma linha dos drivers; o rc.local prendia o `/usr/etc/rc`

- **Sonda do HP** (`x:/sonda.md`, 25-12 16:49, imagem S54F): `net` =
  `SEM-DRIVER`; `RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0)
  virtio_net=nao(dl=0)`; `mensagens dos drivers (via /var/log/messages)` VAZIO;
  e a lista de processos **sem `log` nem `syslogd`** (nem `random`, `pty`,
  `uds`, `ipc`, `printer`, `update`, `cron`).
- **Causa do silencio**: o `rc.local` (ramo `/etc/girotron-bootlog`) ficava no
  `wait "$usb_startup_pid"` (o worker procura um pendrive em 20 x 90 s) e o
  `/usr/etc/rc` -- que sobe `log -dev /dev/klog` e `daemonize syslogd` DEPOIS
  do rc.local -- nunca chegava la'.  Sem syslogd nao ha `/var/log/messages`
  (`/var/log` -> `/usr/log`): os quatro `dl=0` nao diziam nada.
- **S56** (`_tools/tmp-s56-img.py --final`, 4 ficheiros):
  1. `usr/etc/rc.local` (GT-S56): `wait` do worker do boot-log USB com
     **limite de 60 s** (o worker segue em segundo plano).
  2. `service/rtl8169` (GT-S56, `_tools/tmp-s56-rtl8169-patch.py`): rasto em
     **`/var/run/girotron-rtl8169.log`** (init, anuncio, DL_CONF, probe
     vid/did/BARs, I/O ou MMIO, reset CR/TCR/modelo, MAC, DL_CONF ENXIO/OK) +
     aviso `open ... falhou (errno=N uid=N)`.
  3. `etc/system.conf.d/rtl8169`: `ipc ... vfs` + **`uid 0;`** -- medido: sem
     uid o driver corre com **uid 12** e o `open` de /var/run da' EACCES(13).
  4. `etc/girotron-netinit` (GT-S56): `repor_log` (log+syslogd se faltar
     `/var/log/messages`), `mensagens_rede` (diz quando falta; maiusculas
     `RTL8169:`, `inet:`, `eth_`; 120 linhas), `rasto_driver` no fim do log,
     **16 (EBUSY) do inet derruba e sobe outra vez** (o inet so' le o
     `/etc/inet.conf` no arranque) e DL_CONF 15 s -> 20 s.
- **Ensaio S56** (QEMU Windows, perfil do HP, `-smp 1`, NIC e1000;
  `_tools/tmp-s56-netdiag.py` + `_tools/tmp-s56/run-qemu.ps1`; serial
  `_tools/tmp-s56/qwin-s56/ser.txt`): `procs` com `random/pty/uds/ipc/log/
  printer/update/cron/syslogd`; `log/syslogd presente`; rasto do rtl8169
  visivel (`init: comecei` ... `DL_CONF -> ENXIO`); `e1000` OK -> DHCP ->
  `CONFIGURADO ip=10.0.2.15` em 57 s.  Apareceu tambem
  `PM: coredump signal 6 for <pid> / girotron` ~90 s depois do desktop (filho
  da sonda de volumes) -- a confirmar no HP agora que ha `/var/log/messages`.
- **Entregavel S56**: sha256
  `9341d28c908c7e21c27402f701df6e816708ba420282cfd86f400ca3f1f32697`
  (S54F em `.img.s55-bak`, `75d63ed5...`).  Suite: **269 testes, 2 falhas**
  (as duas pre-existentes de `test_run_girotron_qemu_image`).
- **Proximo no HP**: `rede` e sonda; o fim do `girotron-net.log` traz o
  `rasto do driver rtl8169` com o ponto onde o 8168 para.


---

## S57 (2026-12-25) -- o "USB" do topo piscava em vez do "NET"; prova de Internet com rota tardia

- **Pedido do operador**: depois de `rede`/`inet` o **"USB" do topo piscava**
  amarelo/cinza; devia ficar amarelo e ser o **"NET"** a mostrar o estado.
- **Causa do piscar** (`minix/commands/girotron/girotron_desktop.c`,
  `refresh_started_indicators`): o `access("/var/run/girotron-usbd.started")`
  era feito em **todas** as iteracoes do ciclo (20 Hz); com o VFS ocupado
  pelo netinit (`service up/down`, `hostaddr` preso 20 s por candidato,
  registos) um `stat` falhado punha cinza num frame e amarelo no seguinte.
- **GT-S57 (desktop, so' o indicador)**: marcadores de `/var/run` lidos no
  maximo **1x/s**, `usbd_started_seen` **pegajoso**, `inet_started_seen`
  precisa de **2 falhas seguidas**.  Binario novo `/usr/bin/girotron`
  **771 016 B md5 `a4bf82af...`** (S56: 770 788 B md5 `b168beb9...`),
  construido de `/root/minix-src` com o objdir `/root/obj.i386` e o wrapper
  `_tools/tmp-s57/nbmake-i386-src` (nunca da arvore nao-PAE de drivers).
  Prova: 45 screendumps (`_tools/tmp-s57/qwin2/shots/`, a 2.4 s) -> `topo.py`
  deu **USB=amarelo(50) NET=amarelo(46) em todos**.
- **Internet nunca era provada**: **nao ha `netstat` nesta imagem** (nem
  `/sbin` nem `/usr/bin`) -> `gw` vazio -> o `ping` publico ficava dentro de
  `if [ -n "$gw" ]` -> `conectividade: nao (gw=desconhecido)` e
  `internet=nao` mesmo com Internet a funcionar.
- **GT-S57 (netinit)**: sem gateway conhecido pinga o endereco publico
  **directo** -- `/sbin/ping -c 1 -w 3` (`8.8.8.8` x2, `1.1.1.1`); o **`-w 3`**
  porque o `ping` do MINIX espera 10 s (`maxwait`) por omissao.  E, porque no
  ensaio `qnet59` o ping logo depois do ACK do DHCP falhou (`1 packets
  transmitted, 0 packets received`) e ~90 s depois respondeu -- **o endereco
  existe antes de a rota por omissao existir** (o `dhcpd` anuncia o router ao
  proprio `inet` por IRDP) -- fica uma **prova tardia em segundo plano** (item
  4c): `sleep 5` e `ping -c 1 -w 2 8.8.8.8` a cada 5 s ate' 30x, que sobe o
  estado a `internet=internet` **so'** se o estado ainda for o
  `CONFIGURADO ... internet=nao` deste script (nunca segura o netinit nem o
  lock, e nao pisa um netinit novo nem um `SEM-IP`).
- **Ensaios** (QEMU Windows, perfil do HP, `-smp 1`, NIC e1000; imagem de
  ensaio `_tools/tmp-s57-netdiag.py`):
  - `qnet59`: DHCP `ip=10.0.2.15`, `internet=nao` com o ping falhado; sem
    `netstat` (a descoberta).
  - `qnet60`: `internet=nao` na hora -> `rede: CONFIGURADO ip=10.0.2.15
    internet=internet (tardia)` -> `/var/run/girotron-net.status` =
    `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`; log
    `conectividade tardia: 8.8.8.8 respondeu ao fim de 5 s`.  **Prova tardia
    validada.**
  - `qnet62` (700 s de QEMU, 70 screendumps a 2.4 s com `seq.py` a partir do
    marcador): desta vez o ping imediato do netinit ja' respondeu
    (`conectividade: internet (gw=desconhecido)`), e `topo.py` deu 51 shots
    `USB=amarelo NET=amarelo` + 19 shots `USB=amarelo NET=verde` -- **USB
    fixo, NET amarelo -> verde**.  Montagem: `_tools/tmp-s57/S57-topo-USB-NET.png`
    (`montage.py`, 4 faixas do topo: 2 amarelas + 2 verdes).
- **Linhagem sem 64 bits**: `scan64.py` (RAM-root: 606 directorios, 5789
  ficheiros, **603 ELF i386, 0 ELF 64 bits**; 285 ficheiros de texto com
  marcas de 64 bits = cabecalhos/manuais da arvore MINIX), `scan64img.py`
  (imagem crua: 13 ELF i386, 0 de 64 bits, 7 falsos positivos) e
  `scan64iso.py` (12 modulos do ISO, todos `classe=1 maquina=3`): `OK` nos
  tres.  Relatorios em `_tools/tmp-s57/scan64.txt`, `scan64img.txt`,
  `scan64iso.txt`.
- **Testes**: `test_girotron_netinit.py` (ping publico sem gateway, `-w 3`,
  prova tardia 4c), `test_girotron_uiG_regressions.py` (1 Hz, pegajoso, 2
  falhas), `test_girotron_rtl8169_trace.py`, `test_girotron_rc_local.py`.
  Suite: **272 testes, 2 falhas** (as duas pre-existentes de
  `test_run_girotron_qemu_image`).
- **Entregavel S57**: sha256
  `2130278cff60cf26e80c88d6fd549e3130ce4ee71145d014225925fb9ed51e52`
  (S56 em `.img.s56-bak`, `9341d28c...`).  Verificado dentro da imagem:
  `usr/bin/girotron` 771 016 B md5 `a4bf82af...`, `etc/girotron-netinit`
  45 651 B sha256 `aa0de15b...` (item 4c na linha 951), `usr/etc/rc.local`
  112 170 B sha256 `df63150c...` (S56, sem marcas S57).
- **Proximo no HP**: `rede`; o topo tem de ficar com **USB amarelo fixo** e o
  **NET cinza -> amarelo -> verde** (verde quando a prova tardia apanhar o
  endereco publico); sonda do `/var/run/girotron-net.status` e do fim de
  `/var/run/girotron-net.log` (`conectividade`, `conectividade tardia`,
  `rasto do driver rtl8169`).

## S58 (2026-12-26) -- o rtl8169 recebia 0 dispositivos do PCI (`sem dispositivo`); ACL por classe + o PCI a varrer o bus que numera + ENXIO em vez de panic

Sonda do operador, 26-12 (duas metades: `x:/sonda.md` 10:24:10, logo depois de
`rede`, e `x:/sonda-1.md` 10:25:26, no fim):

```
rtl8169: probe: pci_first_dev sem dispositivo
rtl8169: DL_CONF -> ENXIO (re_seen=0)
e1000(196646): panic: sys_irqsetpolicy failed: -1
virtio_net(196654): panic: virtio-net: No device found
RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0) virtio_net=nao(dl=0)
```

e no `girotron-pci-init.log` (ultimos 2048 B) 4 buses varridos, 28
dispositivos (`record_irq_begin=27`, o ultimo em `bus=3`, IRQ 19 da ACPI),
`pci_intel_init=0`, `init_complete=0` -- **sem um unico `vid:did` e sem o ACL**
(era `probe_bus_slot` x 1024 linhas).

### O que se fez (GT-S58)

1. `service/pci` (`_tools/tmp-s58-pci-patch.py`): `pci_trace()` livre grava
   `dev <ind> <bus>.<dev>.<func> <vid>:<did> sub ... cls b/s/i`, `acl ...`,
   `first_dev ...`, `reserve ...`, `bridge_bus0`, `bridge_probe`,
   `complete_bridge`; sai o `probe_bus_slot`; o `complete_bridges()` passa a
   **habilitar a ponte** e a chamar `probe_bus(i)` + `do_pcibridge(i)` (o MINIX
   numerava o bus e nunca o varria).
2. `service/rtl8169` (`_tools/tmp-s58-rtl8169-patch.py`): `rl_probe()`
   percorre os visiveis, aceita `rl_aceita(vid,did)` (10ec:* menos 8139 + as
   marcas do ACL antigo), grava `probe: visivel devind=N vvvv:dddd`, trunca o
   rasto em cada arranque.
3. `service/e1000` + `service/virtio_net` (`_tools/tmp-s58-netdrv-patch.py`):
   sem placa respondem DL_CONF **ENXIO** (fim dos dois `panic`); guarda de
   vendor no e1000.
4. `etc/system.conf.d/rtl8169`: `pci class 2/0;` (Ethernet) -- o filtro da
   placa passa a ser o driver.
5. `etc/girotron-netinit`: `conta_sem_placa <cand>` (contagem **antes** do
   `service up`) -> com ENXIO o `hostaddr` e' morto em ~1 s; `rasto_pci()` no
   fim do log; `bounded 4` no `service down` do driver.

### Ensaios (QEMU do Windows, perfil do HP, NIC e1000)

`_tools/tmp-s58/` (`qwin-s58`, `qwin-s58b`, `qwin-s58c`):

- rasto PCI: `dev 2 0.2.0 8086:100e sub 1af4:1100 cls 02/00/00`,
  `acl entry=2 label=rtl8169_0 endpoint=163877 nrdev=10 nrcls=1`,
  `first_dev caller=163877 acl=1 nrdev=10 nrcls=1`, `first_dev result=1
  devind=2`;
- `rtl8169: probe: visivel devind=2 8086:100e` ->
  `probe: sem placa Realtek suportada (ver visiveis)` -> `DL_CONF -> ENXIO`
  (rejeitou o e1000 sem pendurar nada);
- `DL_CONF: o driver rtl8169 respondeu ENXIO (sem placa) em 1s` -> netinit
  **93 s -> 60/65 s**; `derrubar rtl8169: service down rtl8169_0 exit=0`;
- `ping gw rc=0`, `OK ao fim de 0 x 5 s` (8.8.8.8), estado final
  `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`; zero `panic`;
- topo (screendumps): USB=amarelo fixo, NET cinza -> amarelo -> **verde**
  (`_tools/tmp-s58/S58-rede-PCI-ACL.png`).

### Testes e entregavel

- `_tools/tests/test_girotron_s58_rede_pci.py` (9 OK); suite **281 testes, 2
  falhas** (as duas pre-existentes de `test_run_girotron_qemu_image`).
- Entregavel S58 sha256
  `91d1edce3af77904efbd08ed1a4d583a29e2f0d6e2d52579378a0f7ad63552e6`; S57 em
  `.img.s57-bak`; `scan64img.py` -> `OK: nenhum ELF 64 bits`.
- Diario completo: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 24.

### Proximo passo no HP

Instalar a S58 e correr `rede`.  No fim do `girotron-net.log` (e no
`girotron-pci-init.log`) o `dev ... cls 02/00/00` traz o ID verdadeiro da placa
e o `acl ... nrcls=1` confirma o ACL por classe: com `10ec:xxxx` o rtl8169 tem
de fechar o `DL_CONF -> OK`; se o `cls 02/00/00` nao aparecer, a placa ficou
fora da tabela do PCI (ver `complete_bridge`/`bridge_bus0`); se aparecer com
outro vendor, nao ha driver no MINIX -- parar e falar com o operador.

---

## S59 (2026-12-26) -- a placa do HP e' Broadcom BCM5762 (14e4:1687): driver novo

### O que a sonda S58 provou

A sonda do HP (26-12 14:32/14:34) fechou a duvida do S58:

    girotron-pci-init.log: dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00
    acl entry=2 label=rtl8169_0 endpoint=163875 nrdev=10 nrcls=1
    first_dev result=1 devind=27
    rtl8169: probe: visivel devind=27 14e4:1687
    rtl8169: probe: sem placa Realtek suportada (ver visiveis)
    rtl8169: DL_CONF -> ENXIO (re_seen=0)

O ACL por classe funcionou (o driver viu a placa), o filtro do driver
rejeitou-a (nao e' `10ec:*`) e o ENXIO chegou em 1 s.  `14e4:1687` e'
**Broadcom BCM5762** (NetXtreme; `103c:2215` = HP) e o MINIX nao tem driver
Broadcom (`drivers/net`: rtl8139, rtl8169, e1000, virtio_net, atl2, fxp,
dp8390, dp158x, orinoco, lance).

### O que se fez (GT-S59)

- **`service/bcm5762`** (driver novo): nucleo tg3 do **iPXE**
  (`tg3.c`/`tg3_hw.c`/`tg3_phy.c`/`tg3.h`, GPL2) portado para userland com a
  ligacao `libnetdriver` do rtl8169 (DL_CONF/DL_READV_S/DL_WRITEV_S/
  DL_GETSTAT_S, estados BCF_*) e o ASIC 5762 tratado como no tg3 da Linux 6.6:
  `ASIC_REV_5762`, leitura em `TG3PCI_GEN2_PRODID_ASICREV`, `57765_PLUS`
  (CPMU, `DMA_RWCTRL_DIS_CACHE_ALIGNMENT`), PHY `0x85803780`
  (`TG3_PHY_ID_BCM5762`).  Um so' `alloc_contig` (151 552 B) para status
  block + aneis (512 prod/512 retorno/512 TX) + 16 buffers RX e 32 TX de
  2048 B; RX com fila de 16 pendentes (`bcm_readv_s` so' repoe o descritor
  depois da copia); TX com 60 B de pad e `TXD_FLAG_END`; IRQ INTx com ACK no
  `int_mbox` e rearm `last_tag << 24`; relogio de 1 s a chamar
  `tg3_setup_phy` enquanto o link nao sobe; MAC do SRAM/NVRAM (fallback
  `02:47:54:00:57:62`).
- **`etc/system.conf.d/bcm5762`**: `pci device 14e4:1687; pci class 2/0;`
  (`UMAP`/`IRQCTL`/`DEVIO`, ipc com `pci inet lwip amddev`).
- **`etc/girotron-netinit`**: `bcm5762` na lista cega em 2.o
  (`for cand in rtl8169 bcm5762 e1000 rtl8139 virtio_net`, `($i/5)`),
  `conta_sem_placa bcm5762` (le o rasto dele), `preparar_rasto()` (ver
  abaixo) e `rasto_driver` com queda para `/tmp/girotron-bcm5762.log` e para
  as linhas `bcm5762` do `/var/log/messages`.

### Tres correccoes que so' os ensaios apanharam

1. **`pm_cap` a 0**: o `tg3_get_eeprom_hw_cfg` escrevia em
   `pm_cap + PCI_PM_CTRL`; com `pm_cap == 0` isso caia no `PCI_COMMAND`
   (offset 4) e limpava `IO|MEM` -> a placa ficava sem BAR.  O iPXE nao o
   preenchia; o bcm5762 faz `tp->pm_cap = bcm_find_cap(tp->pdev, 0x01)` antes
   do `tg3_get_invariants()`.
2. **Rasto em /var/run sem aparecer (qwin-s59d/e)**: o driver da'
   `errno=13 (EACCES)` porque um servico do MINIX corre como `SERVICE_LOGIN`
   (**uid 12**, `commands/service/parse.c:do_config`) e o `/var/run` (e o
   `/tmp`, modo `0o40755`) sao do root.  O rtl8169 do S56 so' escrevia quando
   o ficheiro ja' existia.  Regra **GT-S59**: o netinit, como root e antes do
   `service up`, cria e faz `chmod 666` a
   `/var/run/girotron-rtl8169.log`, `/var/run/girotron-bcm5762.log` e
   `/tmp/girotron-bcm5762.log` (`preparar_rasto()` em `tentar_candidato`); o
   `unlink()` do driver falha (uid 12 dentro do 0755 do root) e e' inofensivo.
   O `bcm_num()` escreve **sempre** tambem em `printf` (vai para o
   `/var/log/messages`, que a sonda le) e diz o errno se o `open` falhar.
3. **Lixo nas linhas** (`Høÿïù8...bcm5762: init: buffers prontos`): depois de
   `buf[n++] = '\n'` a linha ficava sem NUL (o `\n` caia por cima do NUL do
   `vsnprintf`) e o `printf("%s", buf)` lia a pilha.  O rtl8169 nunca deu por
   isso (so' escreve no ficheiro com `write(fd, buf, n)`).  Corrigido com
   `buf[n] = '\0'`.

### Ficheiros e ensaios

- Driver: `_tools/tmp-s59/src/bcm5762/` (`bcm5762_a..g.c`, `bcm5762.h`,
  `bcm5762_softc.h`, `mii_shim.h`, `tg3_tail_a/b/c.h`, `Makefile`,
  `bcm5762.conf`); montagem `python3 _tools/tmp-s59-adapt.py`; build
  `sh _tools/tmp-s59-build.sh` (arvore `/root/minix-nonpae-fix-ps2`, objdir
  `/root/obj.i386-nonpae`, 0 warnings).
- Imagem: `python tmp-s59-img.py --build|--final` (add `service/bcm5762` 755,
  `etc/system.conf.d/bcm5762` 644, replace `etc/girotron-netinit`).
- Ensaio: `python tmp-s59-netdiag.py` + `_tools/tmp-s59/run-qemu.ps1` (perfil
  do HP, NIC e1000).  Resultados: `qwin-s59e` (encaixe do netinit),
  `qwin-s59f` (o `errno=13 uid=12` e o lixo), `qwin-s59g` (final: rasto
  completo em `/var/run/girotron-bcm5762.log`, `DL_CONF -> ENXIO (seen=0)`,
  `RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=OK`,
  `CONFIGURADO ip=10.0.2.15 internet=internet`).
- Cartao de prova: `_tools/tmp-s59/S59-bcm5762.png` (`prova.py`) -- sonda do
  HP, ensaio qwin-s59g, rasto do driver e as correccoes.

### Testes e entregavel

- `_tools/tests/test_girotron_s59_bcm5762.py` (**19 OK**);
  `test_girotron_netinit.py` com a lista nova (5 candidatos).  Suite completa:
  **299 testes, 2 falhas** (as duas pre-existentes de
  `test_run_girotron_qemu_image`).
- Entregavel S59 sha256
  `8c29a8e7d818366c4722c434394b7913c91143eb37573b4b6fbb53319c076587` (S58 em
  `.img.s58-bak`); `scan64img.py` -> `OK: nenhum ELF 64 bits`; `service/bcm5762`
  108 106 B sha256 `7d52b6a3...`.
- Diario completo: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 25.

### Proximo passo no HP

Instalar a S59 e correr `rede` (ou o botao INET).  No fim do
`girotron-net.log` o `rasto do driver bcm5762` tem de mostrar
`probe: visivel devind=27 14e4:1687` (e **nao** "sem Broadcom BCM5762") e, no
HP, os marcos seguintes do tg3 (`tg3_get_invariants`, PHY `0x85803780`, MAC,
link).  Se o `DL_CONF` fechar, o `hostaddr` responde e o `dhcpd` configura o
`/dev/eth0`.  Se falhar, ler `/var/run/girotron-bcm5762.log` (ou as linhas
`bcm5762` do `/var/log/messages`) e parar -- o ponto exacto do init fica la'.

## S60 (2026-12-27) -- a rede do HP presa em "A-LIGAR driver bcm5762 (2/5)": o
## `inet` nao subia (EINVAL do VFS) e o `sh` do netinit morria com o lock

**Sonda do HP (27-12 09:19, imagem S59)** -- `x:/sonda-1.md`,
`x:/girotron-bcm5762.log`: o `girotron-net.log` acaba as 09:17:29 em
`derrubar bcm5762: service down bcm5762_0 exit=0`; antes disso o `service` do
`bcm5762` morreu na 1.a tentativa (`no passwd file entry for 'service'`, exit=1)
e subiu com `-c` na 2.a; o `inet` falhou as 3 tentativas (`125`, `1`, `1`) com
`INET-FALHOU`; o `procs` do vigia (39) **nao tem o `sh` do netinit (pid 829)**
e o rasto do bcm5762 **nao tem `DL_CONF recebido`** (o `probe` nunca correu).

**Ponto do erro** (3 camadas, sec. 26.2 do diario):

1. `getpwnam("service")` devolve NULL (`commands/service/parse.c:1082`) porque
   o `open/read` do `/etc/passwd` leva o **EINVAL transitorio do VFS**
   (`servers/vfs/utility.c: fetch_name()` -> `sys_datacopy_wrapper()` ->
   `vm_vfs_procctl_handlemem()`); o `service` sai depressa com exit=1 e sem
   lancar nada.  O mesmo EINVAL explica o `/tmp/girotron-bounded.829: error 22`.
2. As 3 tentativas do `inet` (com `sleep 1`) gastam-se em ~2 s, dentro da
   janela do EINVAL -> `INET-FALHOU`; ao repetir o candidato, depois de
   `derrubar bcm5762`, o **`sh` do netinit desaparece** sem trap (SIGSEGV do VM
   num pagefault que nao conseguiu tratar -- `servers/vm/pagefaults.c`).
3. Sem trap, o `/var/run/girotron-net.lock` fica; o `net_activate()` do desktop
   faz `if (access(lock, F_OK) == 0) return;` e **recusa todos** os `rede`/`inet`
   seguintes: o estado fica `A-LIGAR driver bcm5762 (2/5)` para sempre.
4. O `bcm5762` nao teve culpa: sem `inet` nao ha `DL_CONF`.

**Correccoes (GT-S60, so' `minix/releasetools/girotron-netinit.sh`)**:
guardiao do lock (filho com `kill -0 $net_pid` a 2 s que, se o netinit morrer
sem trap, faz `rmdir` do lock, apaga o pid e publica
`A-LIGAR? netinit (pid N) morreu sem terminar`); `try_driver` com ate' **4
tentativas** de `service up` (1.a sem `-c`, 1 s entre elas); `inet_apontar` com
**6 tentativas / `sleep 2`** (~10 s de janela) e `inet_nosso` (um 16 de um inet
subido por esta chamada e' sucesso); `mensagens_rede` com os filtros
`pagefault`/`VM: `/`sem memoria`/`getpwnam`/`Invalid argument`.

**Ensaio qwin-s60 (QEMU, perfil do HP, NIC e1000)**: netinit em 77 s;
`INET-TENTATIVA` nao apareceu (o EINVAL nao e' reproduzivel no QEMU), rtl8169 e
bcm5762 respondem ENXIO em 1 s, e1000 validado, DHCP 10.0.2.15,
`CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet` (prova tardia),
`ping gw rc=0`, `ping publico rc=0`.  O filtro novo ja' mostrou
`VM: pagefault: SIGSEGV 5 bad addr 0x0` no `/var/log/messages`.

**Testes**: `test_girotron_netinit.py` **30 OK** (2 novos do S60, um deles mata
um netinit real no sandbox e confirma lock/pid/estado); rede 62 OK;
`test_girotron_s60_rede_lock.py` 5 OK; suite
**307 testes, 2 falhas** (as duas pre-existentes de
`test_run_girotron_qemu_image`); `scan64.py` na RAM-root: nenhum ELF 64 bits.

**Entregavel S60**: `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
sha256 `09e123073f1543745f6d25aae5e3d05d7114d5dff476082538f8afeb97bf7192`
(S59 em `.img.s59-bak`, `8c29a8e7...`); `etc/girotron-netinit` 56 288 B sha256
`aa38facb...`; rebuild `python _tools/tmp-s60-img.py --final`; ensaio
`python _tools/tmp-s60-netdiag.py` + `_tools/tmp-s60/run-qemu.ps1`; cartao
`_tools/tmp-s60/S60-rede-lock.png` (`prova.py`); diario
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 26.

**Proximo passo (HP)**: instalar a S60 e correr `rede`.  Se o `sh` morrer
outra vez, o `ping` mostra `A-LIGAR? netinit ... morto` e um `rede` novo ja'
funciona.  Se o `inet` subir com o `bcm5762`, o rasto passa a ter
`probe: visivel devind=27 14e4:1687` + `invariants`/PHY/MAC/link; se nao, o
`derrubar_driver` traz agora as linhas `pagefault`/`VM:`/`sem memoria`.

## S61 (2026-12-27) -- o `bcm5762` NUNCA correu no HP: o `service` saiu com 0 e o
## `bounded` leu um DIRECTORIO como status

**Sonda do HP (27-12 11:16..11:18, imagem S60)** -- `x:/girotron-net.log`,
`x:/sonda.md`:

1. `up bcm5762 ... exit=0` mas o `service` disse
   `"/usr/pkg/etc/system.conf.d/bcm5762", line 1: parse error at ''` e
   `/etc/girotron-netinit: cannot create /tmp/girotron-bounded.902: is a
   directory`: o `bounded` leu o **directorio** como status (`[ -s ]`
   verdadeiro + `cat` do directorio) e o `try_driver` escreveu
   `driver=bcm5762 anunciou-se (exit=0)`;
2. o rasto `/var/run/girotron-bcm5762.log` ficou **VAZIO** e o rasto do PCI
   nao tem `acl entry=2 label=bcm5762_0` (so' rtl8169_0, e1000_0, rtl8139_0,
   virtio_net_0): **o driver nao chegou a correr**; o `inet` foi apontado a um
   driver que nao existia e o `hostaddr` ficou pendurado no `NWIOGETHSTAT`
   (`DL_CONF: hostaddr ficou pendurado ...`);
3. no fim o `/dev/null` era um DIRECTORIO, o `rmdir`/`rm` do trap deram
   `permission denied` e o guardiao do S60 escreveu `morreu sem trap` com o
   estado final (SEM-DRIVER) ja' escrito;
4. o `service` morre no `config_read` do libc (`lib/libc/gen/configfile.c`:
   `fopen` com errno != ENOENT -> `"<ficheiro>", line 1: <strerror>` +
   `exit(1)`); o EINVAL do VFS cai no `fopen` de
   `/usr/pkg/etc/system.conf.d/<label>` (NAO existe nesta RAM-root -- o
   `_PATH_SYSTEM_CONF_PKG_DIR`).
5. o rtl8169 continua a ver a placa do HP: `probe: visivel devind=27
   14e4:1687` (o bcm5762 e' que faltava correr).

**Correccoes (GT-S61, so' `minix/releasetools/girotron-netinit.sh`, 64 439 B)**:
`bounded` com um ficheiro de status por chamada
(`/tmp/girotron-bounded.$$.$bounded_seq`) e so' ficheiro regular
(`[ -f ] && [ -s ]`); `service_falou_no_log` (saida do `service` com
`parse error`/`Invalid argument`/`no passwd`/`not found in`/`couldn't get
stat`/`is a directory` -> tentativa falhada mesmo com exit=0, no driver e no
inet); `driver_tem_rasto` (rtl8169/bcm5762 tem de ter `anunciado` no rasto e o
`preparar_rasto <cand>` trunca-o); `service up ... -config
/etc/system.conf.d/<cand>` (um `fopen` so'); `derrubar_driver` traz o rasto do
candidato derrubado; guardiao so' publica `A-LIGAR?` quando o estado e'
`A-LIGAR`; `diagnostico_vfs` no SEM-DRIVER (`/dev/null`, `/tmp`, `/var/run`,
linhas VM/VFS); `mensagens_rede` com `out of memory`/`bogus endpoint`/
`handle_memory`/`anon_pagefault`/`ENOMEM`/`VFS`.

**Ensaio qwin-s61 (QEMU, perfil do HP, NIC e1000)**: netinit em 90 s;
`-config /etc/system.conf.d/<drv>` aceite; rtl8169 e bcm5762 com rasto
(`anunciado`) e `acl entry=2 label=bcm5762_0` no PCI, ENXIO em 1 s; e1000
validado, DHCP 10.0.2.15, `CONFIGURADO driver=e1000 ip=10.0.2.15
internet=internet`, `ping gw rc=0`, `ping publico rc=0`.

**Testes**: `test_girotron_netinit.py` **35 OK** (5 novos do S61, dois de
comportamento: a funcao `service_falou_no_log` contra as saidas do HP e o
`try_driver` contra um `service` falso que sai com 0 e imprime o `parse
error`); `test_girotron_s61_rede_driver.py` 5 OK; `scan64.py`: nenhum ELF 64
bits.

**Entregavel S61**: `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
sha256 `0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119` (S60 em
`.img.s60-bak`, `09e12307...`); `etc/girotron-netinit` 64 439 B sha256
`aee6fd4b...`; rebuild `python _tools/tmp-s61-img.py --final`; ensaio
`python _tools/tmp-s61-netdiag.py` + `_tools/tmp-s61/run-qemu.ps1`; cartao
`_tools/tmp-s61/S61-driver-verificado.png` (`prova.py`); diario
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 27.

**Proximo passo (HP)**: instalar a S61 e correr `rede`; o log passa a mostrar
`-config /etc/system.conf.d/bcm5762` e, se o `service` falhar no VFS,
`o service disse erro de config/VFS; tentativa nao conta` (repete 4x) ou
`o rasto nao tem 'anunciado' (nao arrancou)`.  Com o driver a correr, o rasto
do bcm5762 passa a ter `probe: visivel devind=27 14e4:1687` + `acl
label=bcm5762_0` no PCI + `DL_CONF`.  Se os 5 falharem, o `diagnostico VFS`
diz se o VFS/mfs esta' degradado (`/dev/null` DIRECTORIO).

