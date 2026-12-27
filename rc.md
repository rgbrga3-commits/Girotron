# rc.md — Estado do `rc.local` e partes vitais do teclado/ratinho

> **Objectivo:** registar, num só sítio, como o arranque actual mantém o
> teclado e o ratinho vivos, para ninguém perder a linha de funcionamento.
> Este documento é só registo — **não altera código nenhum**.
>
> Fontes (lidas no disco em 2026-12-14):
> - `minix/releasetools/girotron-15b-rc.local` — 109963 B, sha256
>   `10bf8f898e462fd3cdb8f300e54db2d1ba1cf14a97e80d25773656be5d5facd1`
>   (idêntico ao da imagem que arranca, `girotron-15b-eolita-noscan.img`).
> - `minix/commands/girotron/girotron_desktop.c` — o lado que consome a
>   entrada (só a parte de input interessa aqui).
>
> As linhas citadas são as **actuais** nestes dois ficheiros; se o código
> mudar, actualizar este documento na mesma alteração.

---

## 1. Estado actual do RC (resumo)

O `rc.local` da linha 15b é o da imagem `girotron-15b-eolita-noscan.img`
(109963 B). **Não se mexe nos mounts nem no arranque dos serviços de disco**
(regra dura em `.clinerules`): subir `devman` antes do `mount`, ou repetir
`mount -t devman`/`mount -t procfs` no arranque, partiu as unidades do HD no
HP real. O som **nunca** arranca no boot (só depois das partições montadas, a
pedido) e a rede é manual (`/etc/girotron-netinit`, a pedido).

Para o teclado/ratinho, o essencial é a **ordem** seguinte — primeiro o
framebuffer, **depois** os serviços de entrada:

```
kernel (menu 1..7, BOOT=97916 nextboot)
  └─ rc.local
       ├─ launch_desktop()            rc:154   (desktop em fundo)
       │     └─ espera /var/run/girotron.desktop.ready  (rc:160-177, até 600 s)
       │           └─ start_keyboard_services()         rc:596
       │                 ├─ /service/input  -dev /dev/kbdmux   rc:598-599
       │                 └─ /service/pckbd                     rc:600-601
       │                 └─ girotron_input_report()            rc:611-623
       ├─ worker USB (só com girotron_usb_experimental=yes)
       │     ├─ devman + /sys (rc:1189-1213)   [sensível: ver §4]
       │     ├─ PCI (rc:1297-1309)
       │     └─ /service/usbd (rc:1505, uma vez por boot)
       └─ HDC/pendrive: NÃO sondado no boot (rc:1053-1071, ver §3)
```

O desktop, por seu lado, só publica `girotron.desktop.ready`
(`publish_desktop_ready()`, desktop:15563) **depois do primeiro frame**
(desktop:16009) — e só então abre a entrada (desktop:16040-16043). É esta
sincronia que impede o ecrã preto “à espera do teclado”.

---

## 2. Partes vitais do teclado/ratinho (não perder)

### 2.1 `rc.local:154` — `launch_desktop()`
Lança o desktop e, em paralelo, um supervisor que:
- espera até 600 s pelo marcador `/var/run/girotron.desktop.ready`
  (rc:160-166);
- se o marcador nunca aparecer, marca `input`/`pckbd` como
  “desativado (primeiro frame nao ficou pronto)” e desiste (rc:167-174);
- aparecendo, chama `start_keyboard_services` (rc:175-176).

**Porquê:** manter o servidor de entrada fora da janela “ecrã escuro antes do
primeiro frame”. O desktop volta a tentar abrir a entrada no ciclo, sem
reiniciar (desktop:13774, 16241, 16446).

### 2.2 `rc.local:596` — `start_keyboard_services()`
Arranca, por esta ordem:
1. `/service/input -dev /dev/kbdmux` (rc:598-599) — o servidor que publica
   `/dev/kbdmux` e `/dev/mousemux`;
2. `/service/pckbd` (rc:600-601) — o teclado PS/2 (e a emulação PS/2 do rato
   USB que o BIOS faz) que alimenta o `input`;
3. `girotron_input_report()` (rc:611-623) — regista `kbdmux=presente/ausente`
   e `mousemux=presente/ausente`: é a linha que, na consola série, diz se a
   entrada existe **antes** de o desktop a abrir.

**Regra de ouro:** o ratinho (`usb_hid` → `input` → `/dev/mousemux`) depende
desta cadeia inteira; sem `input` de pé não há `mousemux`, e sem `pckbd` não
há teclado PS/2 nem a emulação do BIOS.

### 2.3 `rc.local:539` — `start_boot_service()`
É a única forma provada de subir serviços no boot:
- `run_with_timeout 20 /bin/service -c up "$service_path" "$@"` (rc:554);
- aceita `exit=0` **e** `exit=16` como sucesso (rc:570);
- o `error 215` (“endpoint anterior morto”) é **benigno** —
  `filter_service_output()` (rc:507-537) marca-o como
  `aviso RS (inofensivo)` e o arranque continua;
- grava `service up <path> exit=<n>` em `/var/run/girotron-input.log`
  (para `input`/`pckbd`, rc:547) ou no log HDC.

**Nunca** inventar `-label` nestas chamadas: o RS só aceita labels que
existam em `/etc/system.conf(.d)`. Um label inventado devolve 215 e, se o
chamador o tratar como falha, a funcionalidade morre em silêncio (foi o que
aconteceu ao som e à rede quando foram “corrigidos” a pedido).

### 2.4 Lado do desktop que consome isto (`girotron_desktop.c`)
- `open_input_devices()` (desktop:13135) abre `/dev/kbdmux` e
  `/dev/mousemux` com `O_NONBLOCK` e **nunca bloqueia a interface**: sem
  entrada, o desktop abre na mesma e volta a tentar no ciclo
  (`try_reopen_input_devices()`, desktop:13837 — só trata de fds **fechados**);
- `start_input_reader()` (desktop:15746) faz `fork()`; o filho
  (`input_reader_loop`, desktop:15669) é o único dono dos fds e entrega os
  eventos ao pai por um pipe não-bloqueante — o ciclo principal nunca prende
  no `select()`/`read()` do mux;
- **correcção de 2026-12-14 (`input_reader_reopen_devices`, desktop:15654):**
  o filho fecha os fds herdados do pai e reabre os dispositivos ele próprio
  (sem `O_NONBLOCK`), logo após o `fork()`, após 30 ciclos de `select()` sem
  eventos e em erro de `select()`. Sem isto, fds abertos **antes** de o
  servidor `input` existir ficavam mudos para sempre — interface visível,
  teclado/ratinho mortos;
- o pai relança o leitor depois de reabrir (`start_input_reader()` em
  desktop:16453).

**Não mexer sem autorização** (zonas sensíveis em `.clinerules`):
`open_input_devices`, `start_input_reader`, `handle_key`/`handle_mouse`, o
ciclo principal (`select`), os `draw_*`, `/usr/etc/rc.local` e a lista de
serviços.

---

## 3. USB: o que NÃO pode voltar

- **O arranque NÃO sonda o disco USB** (política de 2026-12-12,
  rc:1053-1071): com `girotron_boot_usb_probe=no` (omissão) o worker não faz
  as 20 tentativas/90 s ao `/dev/usb_disk*` nem o varrimento de 300 s. Numa
  leitura USB pendente (~50 s/operação), o VFS único do MINIX 3.3 bloqueia
  **todas** as escritas — incluindo o `/dev/fb0` do desktop: a interface
  pintava 12-15 frames, congelava e teclado/ratinho morriam. O pendrive
  chega a pedido (F5 no Eolita). Com `girotron_boot_usb_probe=yes` (sysenv)
  volta o comportamento antigo (rc:1597-1610).
- **`usbd` único por boot** (rc:1493-1505): se o `rc` lançar um segundo
  `usbd`, ele reseta a porta e re-enumera o dispositivo, orfanando o
  `usb_storage` já ligado. O marcador `/var/run/girotron-usbd.started`
  impede a segunda origem; o `service -c -n up /service/usbd` (rc:1505) é a
  única subida.
- **UHCI/OHCI/EHCI/xHCI são opt-in** (`girotron_usb_controller`, rc:1050-1052,
  1097): o `usbd` só os toma com o parâmetro forçado no menu ou com
  `girotron_usb_legacy=1`; em `auto` ficam com o BIOS, porque **tomar o OHCI
  acaba com a emulação PS/2 do BIOS** que alimenta `kbdmux/mousemux`
  (ver o comentário em `minix/drivers/usb/usbd/base/i386/usbd_i386.c`,
  `usbd_start_ehci_companion()`).
- **Menu** (`_tools/tmp-menu7-patch.py`, verificado com `tmp-bootcfg.py`):
  opção 3 = `girotron_usb_controller=ohci` **sem** `girotron_usb_legacy`;
  a entrada 1 e as forçadas seguem o texto actual da imagem — não alterar os
  parâmetros USB sem testar no HP real (o QEMU não emula o SMM/legado
  USB-PS2 do BIOS de 2014).

---

## 4. Pontos frágeis conhecidos (ainda abertos)

| # | Sintoma | Onde | Estado |
|---|---|---|---|
| 1 | `devmand error: could not open event file /sys/events bailing out` | `/sys` só é montado no worker USB pós-desktop (rc:1213) | **Corrigido a pedido (2026-12-14):** ver §4.1 — causa é a forma do mount, não o timing |
| 2 | `/var/run/girotron-devmand.status` tratado como directoria (`is a directory`) | quem o cria dentro da imagem | Aberto: confirmar antes de qualquer correcção |
| 3 | `error 215` na série (`specified endpoint is not alive`) | RS, endpoint anterior morto | **Benigno** — `filter_service_output` rc:507-537 marca-o como inofensivo |
| 4 | `HDAudio ativo (/dev/audio)` no boot mas **sem som** | `/service/hdaudio` (driver do projeto) | **Corrigido (2026-12-17):** duas avarias de ABI — `phys_bytes` de 8 bytes do sysroot PAE (o driver compilava com headers PAE para um kernel non-PAE) e a `libsys` do destdir também PAE, que fazia `vm_map_phys` enviar `len=0`. Ver §8.11 do `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`; o veredicto agora está em `/var/run/girotron-hdaudio.status` (`SOM DRV:` no painel, `hdaudio` na sonda) |

### 4.1 RS 215 a pedido (`/proc`, `/sys`, rede, som) — causa e correcção (2026-12-14)

**Diagnóstico provado no RAM-root** (`_tools/tmp-rs-probe*.sh` sobre
`/tmp/final-root.mfs`, só leitura):

- `/etc/system.conf` **tem** `service procfs` (linha 384), `service pci`
  (317), `service devman` (557) e `service es1370`/`es1371` (449/459);
  `/etc/system.conf.d/hdaudio` e `rtl8169` (`type net`, `10ec:8168`) existem.
  Logo **não é falta de definição** — o RS não está a recusar tudo.
- `/etc/fstab` tem **só** `none /sys devman rw,rslabel=devman` — **não tem
  procfs**. `/proc` e `/sys` existem como diretórios vazios.
- Por isso o `mount -t procfs none /proc` **sem `rslabel`** é o pedido errado:
  o VFS pede um label **gerado** (`fs_106_29f`) que o RS não conhece →
  `Request 0x700 to RS failed: specified endpoint is not alive (215)`. A forma
  que já funciona é a do `devman`: `-o rw,rslabel=devman` — o nome **real** do
  serviço.

**Correcções aplicadas (só a pedido, nunca no arranque):**

1. **Rede** (`minix/releasetools/girotron-netinit.sh`): o mount passou a
   `mount -t procfs -o rslabel=procfs none /proc` (com reserva sem label). O
   resto já estava correcto (arranca `procfs` antes, aceita `0|16|215` nos
   drivers NIC) — não foi mexido.
2. **Som** (`som_activate()` em `girotron_desktop.c`): (a) o mesmo
   `rs_try`/`rslabel=procfs`; (b) **bug do `$?` no `try_start`** — a forma
   antiga `if service ...; then return 0; fi; st=$?` perdia o código e
   devolveu sempre `0`, anunciando “ativo” sem som. Agora é a forma do
   `rc.local`: corre, regista `exit=`, aceita `0|16`, trata `215` como
   benigno e repete **uma** vez antes de declarar falha.

**O que isto NÃO toca:** `rc.local` continua o da base (109963 B), sem mounts
novos no arranque; o caminho do HD (`at_wini`/`ahci`) e o input
(`input`/`pckbd`, `launch_desktop -> start_keyboard_services`) estão intactos.
O `/sys` continua a ser montado **só** no worker USB pós-desktop (rc:1193-1216);
se o `error 215` do devman voltar no HP, é o mesmo `rslabel` a verificar
nesse worker — **nunca** antecipar para o arranque sem autorização expressa.

### 4.2 Logs do HP (2026-12-15) — `/proc/pci` ausente, som, reset, rato ×2

Leitura dos logs anexados (`sonda.md`, `girotron-pci-init.log`,
`girotron-net-pci.log`, `devmand-debug.log`):

- **O `/proc` não montou de todo:** `girotron-net-pci.log` = `cat: /proc/pci:
  No such file or directory`. O serviço PCI **inicializou**
  (`pci_intel_init=0`, `init_complete=0` — sucesso em MINIX) mas o nó
  **nunca foi (re)publicado** depois de o procfs montar. Correcção **a
  pedido** no `netinit`: se `/proc/pci` faltar após o mount, tenta
  `service refresh pci` → `service up pci` → `service down pci` + `up`, com
  cada `exit=` no log, e só avança quando o nó existir; se nenhuma forma
  publicar, cai na tentativa directa de drivers (não depende do procfs).
- **Som “toca mas nada sai”:** o `som_activate()` fazia `mknod` manual e
  anunciava “ativo” sem provar os nós. Correcção: nós **só** pelo
  `/dev/MAKEDEV audio mixer` (limpando nós errados antes) e só declara
  activo se `/dev/audio`+`/dev/mixer` existirem **depois** do `service up`
  (`som_ok`). Continua **só a pedido** (ícone SOM / tecla no Player).
- **CTRL+ALT+DEL sem esperar nada:** o script de reinício passou a disparar
  os `service down` em fundo, matar já (SIGKILL) quem segura o VFS/disco e
  chamar `/sbin/reboot|/sbin/poweroff` **sem `sleep` nem `wait`** (o reboot
  continua a ser o do MINIX; não há INT 19 a partir do desktop — é modo real,
  no monitor, opção 7 do menu).
- **Rato ×2:** `process_mouse_events` passou a `cursor += value * 2` (com o
  clamp aos limites do ecrã inalterado).

Nada disto toca no `rc.local`, nos mounts do arranque, no HD nem no arranque
do input. O `/sys`/`devmand` continua só no worker USB pós-desktop.

### 4.3 Teclado/rato mortos — causa na INTERFACE, não no boot (ver `mux.bd`)

**Sintoma (HP real):** teclado/ratinho mortos, embora em QEMU tudo
funcionasse. **Causa:** a emulação PS/2 do BIOS morre quando o worker USB
toma o controlador e **nunca volta a ser servida** na interface — os fds
herdados pelo filho leitor ficam mudos em `select()`. A correcção vive no
desktop: `input_reader_loop` **reabre** `/dev/kbdmux`/`/dev/mousemux` ele
próprio logo após o `fork()` (sem `O_NONBLOCK`), após 30 s mudos e em erro
de `select()`; o pai **não relança** um segundo leitor (`mux.bd` §2).

**Erros a não repetir:** (i) mexer no **boot** (opção 1/`legacy`) achando que
a causa está no menu — a imagem com `legacy=1` na opção 1 está guardada como
`…QUEBRADA-legacy-boot-781ac4d2.img` e a opção 1 voltou a ficar **sem**
legacy, como antes do erro; (ii) fazer `service down/up` do `pci` a pedido
na rede (derruba a enumeração HID). Regras completas: ver **`mux.bd`**.

**Causa seguinte, medida em 2026-12-16 (a fila no devman, pela sonda de
volumes em filho):** o filho da sonda do Eolita (`eolite_diag_child`) percorre
`/dev` e abre nós de bloco (`cNdMpK`, `usb_disk*`); cada uma dessas chamadas é
IPC para o **devman** — o **mesmo** servidor que publica `/dev/kbdmux` e
`/dev/mousemux` em `start_keyboard_services()`. Com a sonda a correr logo no
arranque, esses pedidos ficavam em fila à frente da publicação dos nós e a
interface arrancava **sem teclado e sem rato** (a interface aparecia, mas a
entrada não). Correcção (só na interface, nada no boot/rc/som/rede):
`eolite_diag_autorun` fica a **0** no arranque e a sonda só arranca com a
entrada viva — `eolite_boot_scan_poll()`, no ciclo: **1.º evento de
teclado/rato**, prazo de **90 s** (`EOLITE_BOOT_SCAN_DELAY`) ou pedido
explícito no Eolita / F5.

**Seguimento de 2026-12-17 (lentidão no arranque, sonda que “nunca termina”,
KIL no sítio errado):** três defeitos distintos, todos na interface, nada no
`rc.local`/menu/som/rede:

1. **A sonda competia com a fase pesada do rc.** Depois do 1.º frame o
   `rc.local` ainda toma o disco (`at_wini`/`ahci`), monta as partições e tenta
   o HDAudio. O VFS do MINIX 3.3 é um servidor único: nessa janela qualquer
   leitura de ficheiro (ou escrita no `/dev/fb0`) espera. Com a sonda a arrancar
   no 1.º evento do rato — que é exactamente quando o utilizador mexe — ela
   entrava nessa janela e prolongava a lentidão, com o teclado/rato instáveis.
   Correcção: `eolite_rc_disk_verdict()` lê o veredicto do disco **com o mesmo
   critério do `rc.local`** (`/var/run/girotron-hdc-boot.status` **ou**
   `girotron-at-wini.status` = `ativo|desativado*|indisponivel*|tempo
   esgotado*`; basta um dos dois — em QEMU o worker do HDC sai com 239 sem
   veredicto e o `at_wini` já está `ativo`) e a sonda só arranca
   depois disso (1×/s, cache de 1 s). Sem os ficheiros vale o prazo de 90 s; se
   ficarem em `aguardando`, o tecto é `EOLITE_BOOT_SCAN_WAIT_MAX` = 180 s.
2. **Repetições sem limite útil.** `EOLITE_DIAG_RETRIES` era **45** × 20 s =
   15 min de varrimentos de `/dev` + `mount` FAT/NTFS quando nada montava — a
   “sonda que não termina”, com o input instável de cada vez. Passou a **3**
   (~1 min); depois, só a pedido (F5/Eolita). Uma ronda morta pelo `alarm` não é
   repetida.
3. **O painel de Status montava o procfs.** `status_refresh()` fazia
   `service -c up /service/procfs` + `mount -t procfs` + `service refresh pci`
   num filho. Neste guest/HP o procfs não monta (§4.2) e um `mount` pendente
   prende o VFS: com o painel aberto no arranque o ecrã repetia o último quadro
   (4 capturas idênticas, medido em QEMU). O painel passou a **só ler** —
   `/var/run/*.status`, os nós já publicados e o que a sonda escreveu.
   Nada de `mount`/`service` no painel: se precisar do procfs, é a rede
   (`girotron-netinit`) que o monta, a pedido.

Ver também `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.6 itens 14–17.

---

## 5. Checklist de diagnóstico (teclado/ratinho mortos)

1. **Série do boot:** procurar, por esta ordem,
   `launching desktop` → `entrada kbdmux=… mousemux=…` (rc:617) →
   `USBD: forced host controller(s) ready` / `USBD: EHCI companion …` →
   `HDAudio ativo`. Se `kbdmux=ausente`, o problema está antes do desktop
   (`input`/`pckbd` não subiram — ver `/var/run/girotron-input.log`).
2. **No desktop:** `/var/run/girotron-desktop.log` — ciclos de reabertura do
   leitor (`leitor de entrada…`) mostram se os fds voltaram a acordar.
3. **Regra de ouro:** `service up … exit=16` e `error 215` são benignos;
   `exit=124` é timeout (20 s, rc:554). Não “corrigir” o 215 — foi
   exactamente essa leitura que partiu o som e a rede uma vez.

---

## 6. Inventário de patches/módulos desta linha

- `rc.local` na imagem = o da `eolita-noscan` (109963 B, sha
  `10bf8f89…`). **Não substituir** o `rc.local` nas camadas seguintes
  (`Make-Llama2Image.sh` não o toca).
- Desktop reconstruído a partir de `minix/commands/girotron/`; o leitor de
  entrada com reabertura no filho é a correcção de 2026-12-14
  (`input_reader_reopen_devices`, desktop:15654). A mesma reconstrução leva
  o `rs_try`/`rslabel=procfs` e o `try_start` corrigido do som (§4.1).
- Rede a pedido já levava a ordem provada (procfs antes do mount, `0|16|215`
  benigno); a correcção de 2026-12-14 acrescentou só o `rslabel=procfs` (§4.1).
- Menu 1..7: opção 1 = `ehci+ohci` **sem** `girotron_usb_legacy=1` (como
  antes do erro do boot); opção 3 = `ohci` sem legacy. A causa do
  teclado/rato mortos estava **na interface** (leitor filho), não no boot —
  regras completas em **`mux.bd`** (§4.3).
- Ordem de montagem obrigatória: **menu → monitor (`BOOT=97916`,
  `nextboot`) → FAT do modelo**.
- Imagem de referência actual e sha: ver §8.5 de
  `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`.

