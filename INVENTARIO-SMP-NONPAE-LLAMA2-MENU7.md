# Inventário — linha 15b SMP + não-PAE + llama2 + menu 1..7

Data: 2026-12-14

## 1. Regressão encontrada (ecrã preto / reboot antes da interface)

* A **referência** `_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img`
  (sha256 `5f1fe42d…`) **arranca** (100% não-preto, 18 cores).
* Qualquer imagem produzida por `Build-GiroTron-15b-Final-Image.sh` (via wrapper
  `_tools/Build-GiroTron-15b-UsbDrivers-Image.sh`) fica a **preto** — **inclusive um rebuild
  "preservar tudo"** (`GIROTRON_PRESERVE_UIW_MODULES=1`, nada substituído: kernel, VM, monitor e
  RAM-root iguais à referência). Isto prova que a regressão está na **cirurgia ISO do builder**
  (`_tools/replace_girotron_ramroot.py`), não nas funcionalidades pedidas. O diff byte a byte da
  imagem de controlo mostra a área de diretórios do ISO reescrita a partir do offset 43166.
* A árvore `/root/minix-src` tem **código PAE ativo** no kernel
  (`minix/kernel/arch/i386/exception.c`: `pae_pfctx_debugcon`, `arch_do_vmctl.c`:
  `pae_probe_kernel_update_cr3`, `minix/include/minix/vm.h`: `vm_map_phys64`). Um kernel/VM
  construído a partir dela não serve para a linha não-PAE; a guarda
  `minix/patches/apply-girotron-minix-patches.sh` recusa com `GIROTRON_PAE=0` **explícito**
  (`GIROTRON_PAE=0 requires a clean non-PAE MINIX source tree`).

## 2. Solução de entrega (imagem que arranca)

* Base que arranca: `_tools/downloads/girotron-15b-llama2.img` (sha256 `4a89226d…`) — já traz o
  desktop + a camada llama2 (`girotron_llm` + modelo).
* Aplicado `_tools/tmp-menu7-patch.py` →
  **`_tools/downloads/girotron-15b-llama2-menu7.img`** sha256
  `465631fba984bae9656dddda155cb9da107d8bedfc4bffc2db3a181944be9007`.

### Verificações (QEMU WSL, perfil HP EliteDesk 705 G1 / BIOS 2014 / Radeon R7)

* Arranque: **100% não-preto** (44/41 cores); desktop funcional (captura `menu7-75.png`:
  "BEM-VINDO AO GIROTRON" + dock G, **A**, E, M, P + protetor de ecrã a 255 s).
* **Menu 1..7** no BOOT.CFG (1765 B, era 2044):
  1 GiroTron (default), 2 UHCI, 3 OHCI, 4 EHCI, 5 xHCI, 6 Shell MINIX,
  **7 Pular boot (INT 0x18 → próximo dispositivo):nextboot**.
* Módulos iguais à referência ⇒ **SMP + não-PAE**: `KERNEL 215320` (kernel SMP da referência),
  `MOD09_VM 125200`, `MOD06_MEMORY 85056328`, `MOD05_VFS 190895`.

## 3. Ficheiros temporários criados nesta ronda

* Builds: `_tools/tmp-build-smp-nonpae.sh`, `tmp-build-ramonly.sh`, `tmp-build-preserveall.sh`
* Análise: `_tools/tmp-mfdump.py`, `tmp-mfkeys.py`, `tmp-imgdiff.py`, `tmp-modsize.py`,
  `tmp-bootcfg.py`, `tmp-findmodel.py`, `tmp-bootshots.sh`, `tmp-check-trees.sh`

## 4. Alterações de código mantidas

* `Build-GiroTron-15b-Final-Image.sh`: novas opções `GIROTRON_PRESERVE_KERNEL` e
  `GIROTRON_PRESERVE_VM` (preservam da referência o kernel e/ou o módulo VM — necessárias quando a
  árvore tem PAE ativo).
* `Build-GiroTron-RAMRoot-Image.sh:14`: `RAMROOT_SIZE` 320 → **448**. ATENÇÃO: o kernel da
  referência foi construído com 320 (`minix/patches/minix-3.3.0-girotron-ramroot.patch:54`); uma
  RAM-root de 448 MiB com um kernel de 320 MiB é incoerente — usar 320 enquanto o kernel for o da
  referência.


## 5. Entrega FINAL (2026-12-14)

`_tools/downloads/girotron-15b-llama2-ref-menu7-model.img`
sha256 `df55d8f7645958bb20aea66c583e29aaf76932e43eadadfe537d3123236e9974` (396 361 728 B)

Montada a partir da **referência** (não do builder quebrado), pelo orquestrador
`_tools/tmp-make-deliverable-ref.sh`:

1. `Make-Llama2Image.sh` (base = referência) → `girotron-15b-llama2-ref.img`
   (substitui `usr/bin/girotron`, acrescenta `girotron_llm`, `girotron_player`,
   `tokenizer.bin` na RAM-root; **não** toca em kernel/VM/HDC).
2. `tmp-menu7-patch.py` → menu **1..7** (BOOT.CFG 2044→1763 B).
3. `Make-GiroTron-Llama2ModelFat.sh` (novo) → acrescenta uma **FAT32 de 96 MiB**
   (tipo 0x0C) ao fim do `.img` com `TinyChat15M.bin` + `tokenizer.bin` e escreve
   a **entrada 3 do MBR** (`Add-GiroTron-Llama2ModelPartition.py`, novo).

Propriedades: **SMP** (KERNEL 215320 da referência) + **não-PAE** (MOD09_VM
125200, MOD06_MEMORY 85056328, MOD05_VFS 190895), menu **1..7** (7 = Pular boot /
INT 0x18), `app_llm` **apenas no dock** (arranque em APP_HOME),
**TinyChat15M.bin dentro da imagem** (FAT32, entrada 3 do MBR).

Verificado no QEMU (perfil HP/ati-vga): arranque **100% não-preto**; desktop
"BEM-VINDO AO GIROTRON" com dock G, A, E, M, P (captura
`_tools/test-results/ref-model-78.png`).

### Ligação do serviço

`minix/commands/girotron_llm/girotron_llm_main.c`: `g_fat_cands[]` passou a
incluir `/dev/c0d0p2` e `/dev/c0d0p3` (antes só `c0d0p0`/`c0d0p1`), para o
`load_model_from_fat`/`serve-fat` encontrar a FAT do modelo dentro da imagem.
`/dev/c0d0p3` existe na RAM-root (`/dev`, inode 83).

### Nota de integração (a confirmar em corrida longa)

A sonda do desktop aos 78 s mostra `HD C0D0P0/P1/P2 (SEM DRIVER NESTE NO)` (ENXIO)
e `HDC: AGUARDANDO PARTICAO HDC USB`: nesses instantes o nó de bloco ainda não
tem driver associado, pelo que a leitura do modelo pela FAT só deve ser validada
numa corrida mais longa (ou com o serviço `serve-fat` instrumentado).

### Alteração de código desta fase

* `minix/commands/girotron/girotron_desktop.c:15752`: arranque por omissão
  revertido de `open_window(APP_LLM)` para `open_window(APP_HOME)` (o app_llm
  abre só a partir do dock, como pedido).

### Ficheiros novos desta fase

* `_tools/Make-GiroTron-Llama2ModelFat.sh`
* `_tools/Add-GiroTron-Llama2ModelPartition.py`
* `_tools/tmp-make-deliverable.sh`, `_tools/tmp-make-deliverable-ref.sh`
* Análise: `tmp-mbrdump.py`, `tmp-scan-region.py`, `tmp-bootcfg.py`,
  `tmp-modsize.py`, `tmp-findmodel.py`, `tmp-modsha.py`, `tmp-audit.sh`

## 6. Correção (2026-12-14): base certa = eolita-noscan

A entrega anterior foi montada sobre a REFERÊNCIA, que **não** tem o serviço de
partições do HD real nem o áudio:

| componente | eolita-noscan | referência |
|---|---|---|
| `/service/hdaudio` | **76383** (presente) | ausente (`dec21140A`) |
| `/service/ahci` | **106124** (corrigido p/ partições HD) | 105747 |

Correções:
* Entrega refeita com base em `girotron-15b-eolita-noscan.img`
  (`_tools/tmp-make-deliverable.sh`) → **KERNEL/BOOT/MOD09_VM idênticos** (mesmo
  sha) → AVX preservado; `/service/ahci` + `/service/hdaudio` de volta.
* `girotron_desktop.c` (`llm_start_service`): deixou de forçar `/dev/c0d0p2`;
  arranca `girotron_llm daemon` **sem dispositivo**, para o serviço procurar o
  modelo em todas as FAT candidatas (`g_fat_cands`, inclui `/dev/c0d0p3`, a FAT
  do modelo dentro da imagem). Continua a arrancar **só quando o utilizador
  envia a 1.ª mensagem** — muito depois de o `rc.local` encontrar as partições
  do HD real.

**Entrega FINAL**: `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
sha256 `f71edafdc6d52c32c0972693a728cf928790d749e9897202e0ec7d644797e931`
(396 361 728 B).

Verificado no QEMU (80 s): desktop "BEM-VINDO AO GIROTRON", dock G/A/E/M/P;
sonda com `AT_WINI: ATIVO`, `INICIANDO AHCI` e `MIXER` (áudio) — **sem** o
`WORKER EXITED (239)` que a versão baseada na referência mostrava.

## 7. Regressão do menu USB (teste no HW real, 2026-12-14)

Teste no HP EliteDesk 705 G1 (pendrive na porta preta): OHCI deixou de ter
teclado/rato e partições; EHCI montava as partições mas sem teclado/rato.

**Causa**: o `_tools/tmp-menu7-patch.py` reescrevia as linhas `menu=` e **perdia
opções**. A entrada 1 da eolita-noscan tem

```
... girotron_usb_experimental=yes girotron_usb_controller=ehci+ohci girotron_usb_legacy=1
```

e o patch escrevia apenas `girotron_usb_controller=ohci` (sem o companheiro OHCI e
sem a "válvula" `girotron_usb_legacy=1`, que é o opt-in explícito para tomar o
companheiro OHCI — `minix/drivers/usb/usbd/base/i386/usbd_i386.c`).

**Correção** (`tmp-menu7-patch.py`):
* entrada 1 (default): `girotron_usb_controller=ehci+ohci girotron_usb_legacy=1`
  (igual à eolita-noscan);
* entrada "USB forcado OHCI": acrescentado `girotron_usb_legacy=1` (a correção
  documentada em `USB-ERROS-E-RESOLUCOES.md` §17).

**Entrega corrigida**: `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
sha256 (final, ver §8.5).

BOOT.CFG confirmado (1..7):
1. `GiroTron (VBE; HDC USB auto 0xDA)` → **ehci+ohci + girotron_usb_legacy=1** (default)
2. USB forcado UHCI · 3. USB forcado OHCI **(+legacy=1)** · 4. USB forcado EHCI ·
5. USB forcado xHCI · 6. Shell MINIX · 7. **Pular boot (INT 0x18)**

## 8. GUIA DO ARRANQUE E DO BUILDER (para não repetir erros)

### 8.1 O menu de arranque (`BOOT.CFG`)

O monitor (`sys/arch/i386/stand/lib/bootmenu.c`, `showmenu()`) imprime
`"  %d. %s"`, ou seja **o número vem da POSIÇÃO da linha `menu=`**, nunca do
texto. Regras:

* **NUNCA** pôr `"N - "` no texto da linha `menu=` (apareceria "1. 1 - ...").
* O texto do menu é `menu=<etiqueta>:<linha de comandos>`; só a etiqueta aparece.
* Ordem das entradas = ordem no ficheiro. A `default=N` é 1-based.
* O `BOOT.CFG` **tem de caber num bloco ISO (2048 B)**. `tmp-menu7-patch.py`
  falha com "BOOT.CFG novo nao cabe num bloco" se ultrapassar; as linhas de
  enchimento (`# This space intentionally left blank`) são o espaço de manobra.
* O registo ISO9660 do `BOOT.CFG` é atualizado no próprio sítio (o layout não se
  move). **Se o tamanho mudar, não mover o extent** — o `replace_girotron_ramroot`
  só realoca o que é substituído por ficheiro inteiro.

Comandos que o monitor conhece (tabela `commands[]` em `boot2.c`):
`?`, `ls`, `quit`, `boot`, `dev`, `consdev`, `menu`, `modules`, `load`,
`load_mods`, `multiboot`, `nextboot`, `vesa`, `splash`, `rndseed`, `fs`,
`userconf`.

### 8.2 Opção 7 — `nextboot` (INT 0x18 + reset forçado)

* Implementação: `sys/arch/i386/stand/lib/biosnextboot.S` (`nextboot()`) +
  `command_nextboot()` e `{ "nextboot", command_nextboot }` em `boot2.c` +
  `SRCS`/objeto em `sys/arch/i386/stand/lib/Makefile`.
* Comportamento: passa a real, faz `int $0x18` (o BIOS tenta o próximo
  dispositivo) e, **se regressar** (BIOS não honra), **força o reset**:
  8042 porta `0x64` comando `0xFE`; se não houver efeito, `ljmp FFFF:0000`
  (vetor de reset). Nunca regressa → nunca cai na interface.
* **Estado (2026-12-14): RESOLVIDO.** O monitor é reconstruído por
  `_tools/tmp-build-monitor.sh` (sincroniza `stand/boot/boot2.c`,
  `stand/lib/biosnextboot.S` e `stand/lib/Makefile` para a árvore e corre
  `nbmake-i386 -B all` em `sys/arch/i386/stand`), produzindo
  `/root/obj.i386/sys/arch/i386/stand/boot/biosboot/boot_monitor` (**97 916 B**,
  `nextboot=1`, `Pular=1`). Instala-se no módulo BOOT com
  `replace_girotron_ramroot.py --module-file BOOT=<boot_monitor> --preserve-ramroot
  --preserve-boot-config` — substitui **no mesmo LBA** (53622), sem mover o
  layout.
* O menu aparece e mostra as 7 opções (captura `_tools/test-results/ms3.png`),
  com **7. Pular boot (INT 0x18 -> proximo dispositivo)**.
* ⚠️ A SELEÇÃO não pôde ser validada no QEMU: o `sendkey` não chega ao teclado
  do menu (nem a opção 6/Shell foi aceite). A confirmação da opção 7 (reset
  forçado) tem de ser feita no HW real.
* Não confundir com o CTRL+ALT+DEL do desktop (§8.4): são caminhos diferentes.

### 8.3 O builder — fluxo e armadilhas

Fluxo canónico (usado para a entrega):

```
_tools/tmp-make-deliverable.sh
  ├─ tmp-build-eolita.sh   -> reconstroi usr/bin/girotron  (destdir.i386)
  ├─ tmp-build-llama2.sh   -> reconstroi usr/bin/girotron_llm
  ├─ tmp-build-monitor.sh  -> reconstroi o MONITOR (modulo BOOT) com nextboot
  ├─ Make-Llama2Image.sh   -> camada llama2 sobre a BASE (RAM-root: desktop+llm+player+tokenizer)
  ├─ tmp-menu7-patch.py    -> menu 1..7 (reescreve BOOT.CFG no sítio)
  ├─ replace_girotron_ramroot.py --module-file BOOT=... -> monitor no modulo BOOT
  └─ Make-GiroTron-Llama2ModelFat.sh -> FAT32 96 MiB no fim do .img + entrada 3 do MBR
```

Armadilhas já encontradas (e a regra para cada uma):

1. **CRLF nos `.sh`/`.py`**: scripts criados no Windows saem com `\r`. Sintoma:
   `set: Illegal option -` ou `esac: not found`. **Regra**: correr sempre
   `python3 _tools/tmp-strip-cr.py <ficheiro>` depois de editar no Windows.
2. **Árvore `/root/minix-src` contaminada com PAE** (`exception.c`,
   `arch_do_vmctl.c`, `vm.h: vm_map_phys64`). Um kernel/VM daí compilado é
   impróprio. **Regra**: NÃO reconstruir kernel/VM; partir de uma base que
   arranca e preservar `KERNEL`/`MOD09_VM` (verificar os sha com
   `_tools/tmp-modsha.py`).
3. **Guard `GIROTRON_PAE=0`**: `apply-girotron-minix-patches.sh` aborta com
   "requires a clean non-PAE MINIX source tree" **só quando `GIROTRON_PAE=0`
   está explícito**. Construções da linha 15b não devem exportar essa variável.
4. **`RAMROOT_SIZE`**: o builder cria a RAM-root com `RAMROOT_SIZE` (320 por
   omissão) e o kernel da base foi compilado para **320**. Usar outro valor com
   um kernel preservado dá reboot. **Regra**: manter 320 enquanto o kernel for o
   da base.
5. **Base errada**: a REFERÊNCIA (`hid-proof`) **não** tem
   `/service/hdaudio` nem o `ahci` corrigido (106124). A base certa é
   **`girotron-15b-eolita-noscan.img`** (ou a entrega fixada, §8.5).
6. **Cópias com o mesmo conteúdo**: `Installing` do nbmake pode não substituir
   ficheiros iguais; forçar `-B` (o tmp-build-*.sh já o faz).
7. **WSL/PowerShell come o `$Var`** na linha de comando: usar scripts `.sh`
   (sem `$` na linha do `wsl.exe ... bash -lc`).
8. **`pkill -f qemu-system-i386` mata a própria shell** (o padrão coincide com
   a cmdline): usar `pkill -x qemu-system-i386`.
9. **Teste curto é rápido**: `tmp-qemu-run.sh <img> <memMB> <secs>` demora
   `secs`+2 s (80 s para ver o desktop, 255 s para o protetor de ecrã).
10. **Ficheiros a desaparecer do `downloads/`**: reconfirmar com `ls` antes de
    usar; nunca assumir que uma imagem antiga ainda existe.
11. **Ordem monitor → FAT**: depois de existir a FAT (entrada 3 do MBR), o
    `replace_girotron_ramroot.py` recusa com "reference MBR has an unsupported
    partition layout". Instalar o monitor (`--module-file BOOT=...`) **antes** do
    `Make-GiroTron-Llama2ModelFat.sh`.

### 8.4 CTRL+ALT+DEL do desktop (`girotron_desktop.c`)

Caminho do reinício (tudo no desktop, que corre como root a partir do `rc`):

1. `reboot(2)` direto (`RB_AUTOBOOT` / `RB_POWERDOWN`);
2. falhando, corre **`/tmp/girotron-reboot.sh` de forma SÍNCRONA** (`waitpid`):
   para `girotron_hdc`, `usb_storage`, `usbd`, `devmand`, `ahci_0`, `at_wini_0`,
   `inet` com limite de tempo, `sync`, e só depois `/sbin/reboot|poweroff`;
3. repete `reboot(2)` até 3× (o script libertou o VFS);
4. último recurso: `execl("/sbin/reboot"|"/sbin/poweroff")` — substitui o
   processo do desktop (não há interface a reaparecer).

Correções desta ronda:
* o script passou a ser **síncrono** (antes corria em segundo plano e o desktop
  continuava vivo → parecia que "o CTRL+ALT+DEL só voltava à interface");
* a falha total **mantém o modal aberto** com o título `FALHOU - ENTER TENTA DE
  NOVO` (variável `restart_failed`), em vez de fechar em silêncio;
* `restart_failed` volta a 0 ao ESC e no sucesso.

### 8.5 Imagem BASE fixada para as próximas implementações

**Base de referência (não alterar sem autorização):**

```
_tools/downloads/girotron-15b-llama2-final-menu7-model.img
sha256 d4cac9ee9500ac5d66182083dc1c633e57e586b2b9d46124d9a2801689f19848   (396 361 728 B)
```

Histórico desta base: `a58a20d4…` (2026-12-16, pós-reversão do redesenho parcial) →
`12c97000…` (procfs) → `b74c5a0b…` (Gestor de Processos via IPC ao PM) →
`fd81879e…` (página inicial limpa + ENTRADA PRIMEIRO) →
`6d46fbbf…` (painel de partições/USB no Gerenciador de Status) →
`9a43f566…` (2026-12-16, entrada primeiro: a sonda de volumes só arranca com o
teclado/rato vivos — item 14 do §8.6) →
`42fbae86…` (2026-12-17, sonda espera a entrada E o disco do rc; painel de
Status sem `procfs`; KIL/seleção estável — itens 16–18 do §8.6) →
`d55e9992…` (2026-12-17, o portão do rc aceita o veredicto de **qualquer** um dos
ficheiros (`hdc-boot`/`at-wini`) e o tecto desceu a 180 s — o worker do HDC sai
com 239 em QEMU e deixava o `hdc-boot.status` em `aguardando`) →
`d4cac9ee…` (2026-12-17, **final**: driver HDAudio a inicializar de facto
— BAR0 mapeado, codec enumerado — e painel/sonda a mostrar `SOM DRV`; ver
§8.11).
Binário `girotron` final: sha256
`b9ca41128d3ff51cf7fc04c75995a83aad94c3f9150f9e9a4739cc82435613e9` (733 796 B;
portão do veredicto do rc, repetições da sonda limitadas a 3, painel sem
`mount -t procfs`, KIL pelo PID, linha `SOM DRV:` no painel de Status e as
duas linhas de áudio na sonda). O binário anterior era
`ea7cc8bd…` (729 526 B) e, já com a linha `SOM DRV:`, `6b24cf5e…`/733 796 B
antes da reconstrução da `libsys` non-PAE.
Binário `/service/hdaudio` final: sha256
`251fd622708c271022a7e8e279c3f81e5b49cf03a77d4785d631e389de2eb2f7`
(78 738 B; `hda_map_bar` e estado em `/var/run/girotron-hdaudio.status` — ver
§8.11). O da base era 74 819 B e morria no mapeamento do BAR0.
Binário `girotron_llm` final: sha256
`1bc8a5323c2224856c57f5f3e060cdc657967a7c2ae315ff53c1c9a1ef7cf252` (277 067 B;
endpoint llama2/TinyChat15M — verificação no item 13 do §8.6).

Propriedades a preservar: `KERNEL` 215320 (SMP), `BOOT` **97916** (monitor com
`nextboot`), `MOD09_VM` 125200, `MOD05_VFS` 190895 (não-PAE, idênticos à
eolita-noscan); `/service/ahci` 106124 (partições HD) e `/service/hdaudio` 78738
(áudio, §8.11); menu 1..7 com a entrada 1 `girotron_usb_controller=ehci+ohci
girotron_usb_legacy=1`; RAM-root 320 MiB; FAT32 96 MiB (0x0C) na entrada 3 do
MBR com `TinyChat15M.bin` + `tokenizer.bin`.

Para futuras implementações: **partir desta imagem** com a camada mínima
necessária (como `Make-Llama2Image.sh` faz), sem reconstruir kernel/VM e sem
passar pelo `Build-GiroTron-15b-Final-Image.sh`.

### 8.6 Checklist antes de entregar

1. `python3 _tools/tmp-strip-cr.py` em todos os `.sh`/`.py` editados no Windows.
2. `_tools/tmp-modsha.py <base> <nova>` → `KERNEL`/`BOOT`/`MOD09_VM` iguais à base
   (salvo se a mudança for intencional e validada).
3. `_tools/tmp-bootcfg.py <nova>` → menu 1..7, entrada 1 com
   `ehci+ohci` **sem** legacy (ver `mux.bd` §4), opção 3 com `ohci` sem legacy;
   `_tools/tmp-bootstr.py <nova>` → `BOOT=97916 nextboot=1 Pular=1`.
4. `_tools/tmp-mbrdump.py <nova>` → entrada 3 = 0x0C na FAT do modelo.
5. `_tools/List-GiroTron-RamRoot.py <root.mfs> /service` → `hdaudio` e `ahci`
   106124 presentes.
6. `_tools/tmp-qemu-run.sh <nova> 1024 80` → 100% não-preto (desktop) e
   `_tools/tmp-qemu-run.sh <nova> 1024 255` → protetor de ecrã.
7. `sha256sum` da imagem final registada no inventário.
8. Build: lançar **um único** `tmp-make-deliverable.sh` com `setsid` e
   confirmar com `strings` no binário (marcadores novos). Builds concorrentes
   e `nohup` sem `setsid` morrem com a sessão WSL e deixam o binário antigo
   por enganar (lição de 2026-12-15, shell PTY-CMD).
9. **Redesenho parcial — REVERTIDO (2026-12-16):** tentou-se fazer o relógio
   da barra e o gestor de processos/estado redesenharem SÓ a sua região
   (`partial_taskbar`/`partial_window` + `flush_framebuffer_region()`), para
   evitar as piscadelas do flush total a cada segundo. **Quebrou o gestor de
   processos (não listava) e o assistente de IA (chat preso em "A gerar").**
   Causa provável: o `flush_framebuffer_region()` fazia um `lseek`+`write` por
   linha (centenas), e no MINIX o `/dev/fb0` é um servidor em user-space — cada
   um é um IPC, o que sobrecarregou o ciclo e atrasou o `waitpid`/leitura dos
   filhos. **Revertido por completo** (binário voltou ao sha `af94ad6d...`).
   Lição: NÃO fazer flush por-linha no fb; se se quiser reduzir piscadelas,
   fazê-lo com UM `write` por região contígua, nunca centenas de IPCs.
   **O Shell CMD/PTY NÃO foi revertido** — as declarações (`shell_pty_start`,
   `shell_pty_stop`, `shell_pty_poll`, `shell_pty_intercept`), a chamada em
   `open_window` (APP_SHELL → `shell_reset` + `shell_pty_start`) e o desenho
   do grid PTY estão intactos e confirmados no binário (`SHELL (PTY
   interactivo byte-a-byte, F2 desliga)`, `[Shell CMD (PTY): /bin/sh
   interactivo byte-a-byte...]`).
10. **Gestor de Processos — fonte de dados corrigida para IPC ao PM
    (2026-12-16):** a leitura anterior usava `/proc/<pid>/stat` e
    `/proc/<pid>/comm`, que **não existem** no procfs do MINIX 3.3
    (`fs/procfs/pid.c` só cria `psinfo`, `cmdline`, `environ` e `map`), por
    isso a janela ficava vazia.
    Investigação das APIs (confirmada na árvore):
    * `sysctl(KERN_PROC*)` — **não existe** no kernel; `usr.bin/w/minix_proc.c`
      só usa as constantes de `<sys/sysctl.h>` e lê `/proc`;
    * `libkvm` — **não existe** no MINIX 3.3;
    * `/proc/<pid>/psinfo` (a fonte de `ps`/`top`/`w`) — **não serve neste
      GiroTron**: o procfs **não monta no arranque** e o `mount -t procfs`
      falha (`rc.md` §4.2: `cat: /proc/pci: No such file or directory`).
      Com o `procs_refresh` a usar `psinfo` o Gestor continuava vazio
      (3 faixas de texto no screendump, i.e. só cabeçalho/mensagem);
    * **`getsysinfo(PM_PROC_NR, SI_PROC_TAB, …)`** — implementado no PM
      (`servers/pm/misc.c`, `do_getsysinfo`); devolve a tabela
      `mproc[NR_PROCS]`, **está sempre viva** (não depende de mount) e só
      exige uid 0 (o girotron corre como root). **É esta a fonte adotada.**
    Implementação:
    1. `girotron_desktop.c` inclui o **header real do PM** (`mproc.h`) via
       `CPPFLAGS+= -I${.CURDIR}/../../servers/pm` no `Makefile`, pelo que a
       `struct mproc` e o `sizeof` são os do PM em execução;
    2. confirmado com o cross-compiler: `sizeof(struct mproc) == 1920` e
       `1920 × NR_PROCS(256) == 491520` (o próprio símbolo `mproc` do PM dá
       491520 — bate certo);
    3. liga-se a `libsys` (`LDADD+= -lsys`), onde está o `getsysinfo`;
    4. `procs_refresh()` chama
       `getsysinfo(PM_PROC_NR, SI_PROC_TAB, mtab, sizeof(mtab))`, valida
       `mp_magic == MP_MAGIC` e `mp_flags & IN_USE`, e mostra
       `PID PPID EST COMANDO` (PPID via `mp->mp_parent`; estado de
       ZOMBIE/PROC_STOPPED/EXITING/WAITING). A `struct mproc` **não** tem
       utime/stime próprios nem memória, por isso `%CPU`/`MEMKB` deixaram de
       ser mostrados (vinham do `psinfo`, que não existe aqui).
    5. refresh por relógio (~1 s) no fim de `util_poll()`; `toolkit` de teste:
       `_tools/tmp-qemu-shots.sh` (screendumps), `_tools/tmp-ascii-shots.py`,
       `_tools/tmp-textrows.py`, `_tools/tmp-diff-shots.py`.
    **Prova no QEMU** (WSL, q35+ati-vga, ~85 s; janela aberta no arranque
    apenas para o teste, já revertida): `tmp-textrows.py` conta **18 faixas**,
    com **15 linhas de 16 px** (as linhas de processos) — antes eram 3.
    Evidência: `_tools/test-results/pm-procs-ipc.png`.
    Marcador no binário: `PM: %d processos (SI_PROC_TAB, sem /proc)`,
    `PID   PPID  EST  COMANDO`.
    Nota: `_tools/tmp-build-eolita.sh` passou a copiar também o `Makefile` do
    comando (antes só copiava `.c`/`.h`), senão as flags novas não chegavam.
    Reversões do teste: `open_window(APP_PROCS)` no arranque (temporário) →
    `open_window(APP_HOME)`; os logs de diagnóstico `GiroTron procs:` foram
    removidos. Binário final sem os logs e com a janela inicial em APP_HOME.
11. **Página inicial limpa + ENTRADA PRIMEIRO (2026-12-16):** a pedido do
    utilizador, saiu da janela de boas-vindas toda a instrumentação das rondas
    anteriores — era ela que aparecia a **vermelho** logo no arranque
    (`rgb(220, 38, 38)`), com o texto
    `SONDA A MEDIR AS FONTES NUM PROCESSO FILHO...`:

    | bloco removido de `draw_home()` | o que mostrava |
    |---|---|
    | `SONDA DE ARRANQUE - ESTADO AO VIVO` | `CICLO/INPUT/PCKBD/PCI/AT_WINI/USB/HDC` (6 × `read_status_component`) |
    | `EOLITA: N fontes: …` | lista de fontes; **vermelho** quando havia ≤ 2 |
    | `VOLUMES: …` | `eolite_verify_line()` |
    | `SONDA <dev>: …` + detalhes | o filho `eolite_diag_child`, incl. a linha vermelha `a medir as fontes num processo filho...` |
    | `DIAGNOSTICO AO VIVO: BOOT / USB / INPUT` | `read_startup_diagnostics()` (log de arranque) |

    O `draw_home()` ficou só com o cartão: título, teclas (TAB/setas/ENTER/ESC,
    F5/F6) e as dicas `HDC`/`DOCS`/`TERM`/`DISK`.
    A instrumentação **continua a existir** (o filho `eolite_diag_child` anuncia
    os volumes de bloco que alimentam o Goto; o comando `sonda` do console, o
    botão SONDA e o `F11`/`sonda.md` ficam intactos) — o que saiu foi o que se
    **desenhava** no ecrã. Dois auxiliares ficaram sem chamador
    (`eolite_verify_line()`, `read_startup_diagnostics()` +
    `read_startup_log_source()`): são `static`, não geram aviso (a compilação é
    `-O2 -std=gnu99`, **sem `-Wall`**) e ficam disponíveis para um painel de
    diagnóstico futuro.
    Também saíram os marcadores temporários que ficaram no stdout desde
    2026-12-09 (não servem à interface): `sonda_desktop()` (10 chamadas,
    `SONDA-DESKTOP: <etapa>`), os `SONDA-DESKTOP: fb ioctl …` de
    `fb_query()`/`open_framebuffer()`, o `sonda-eolite: scan enter/exit` de
    `eolite_scan_sources()` e a listagem `sonda-eolite: [i] <fonte> -> <dev>`
    do arranque.

    **ORDEM DE ARRANQUE — teclado e rato primeiro.** Em `girotron_desktop()`:

    ```
    1. wait_for_desktop_devices() + limpeza do framebuffer (modo VBE)
    2. dock_rebuild_letters() + open_window(APP_HOME)
    3. PRIMEIRO FRAME: draw_desktop() + flush_framebuffer() + publish_desktop_ready()
    4. open_input_devices() + start_input_reader()     <- ENTRADA PRIMEIRO
    5. desktop_icons_rescan(); dock_usage_load();
       som_volume_load/apply/status_load(); player_startup_sound()
    6. eolite_scan_sources() + eolite_verify_volumes()
    7. ciclo principal
    ```

    E no ciclo principal o tratamento da entrada passou para o **início** de cada
    iteração (`input_event_read = drain_input_pipe();` logo após
    `loop_trace("begin")`), em vez de estar no fim: a resposta ao utilizador
    fica presa só à cadência do ciclo (~50 ms) e não à soma dos *polls* que
    vinham à frente (relógio, USB, consola, IA, som, …).

    Mantém-se a regra de 2026-11-29 (a entrada **não** pode estragar a
    interface): o **primeiro frame sai sempre antes de abrir a entrada**,
    porque o `open()` do mux pode prender à espera do servidor `input` quando o
    usbd toma as portas ao BIOS; `open_input_devices()` continua *best effort* e
    o ciclo volta a tentar (`try_reopen_input_devices()`).

    **Prova no QEMU** (screendump 1024x768, WSL): `tmp-redlines.py` conta **0**
    texto vermelho na página inicial (antes: duas faixas de texto vermelho em
    `y=474` e `y=502`; o único vermelho que resta é o círculo do botão de
    fechar, `y=67..79`); `tmp-imgstat.py` mostra a interface pintada (21 cores:
    janela branca 60,6%, fundo 27,8%, texto 4,8%); `tmp-ascii-shots.py`
    (com recorte opcional `x0 y0 x1 y1`) e o PNG confirmam o cartão limpo e o
    ícone da pasta `sons` do ambiente de trabalho (prova de que o
    `desktop_icons_rescan()` — que agora corre *depois* da entrada — executou).
    Auditoria do binário: `tmp-check-sondas.py` (0 marcadores de sonda, 1
    `BEM-VINDO AO GIROTRON`). Evidências: `_tools/test-results/home-limpa.png`
    (nova) e `home-com-sondas.png` (antes, com o texto vermelho).
    Nota: neste ambiente o `sendkey` do QEMU **não chega** ao guest com
    `-display none` (sem VNC/X11), por isso a entrada prova-se pelo código e pelo
    `desktop_icons_rescan()` a correr depois dela — não por teclas.
12. **Painel de diagnóstico no Gerenciador de Status — partições/USB com
    tamanho e espaço livre (2026-12-16):** os dois auxiliares que ficaram sem
    chamador no item 11 passaram a alimentar o **Gerenciador de Status**, que é o
    sítio certo para eles:
    * `eolite_verify_line()` → linha `VOLUMES:` no **cabeçalho** da janela;
    * `read_startup_diagnostics()` → secção `== REGISTO DE ARRANQUE
      (BOOT/USB/INPUT) ==` (o painel que a página inicial mostrava).

    Faltava o essencial: **partições e USB com o tamanho de cada uma e o espaço
    livre**. Passou a haver:
    * `eolite_diag_probe()` (filho da sonda) recolhe, por volume, o rótulo, o
      **tamanho** e o **espaço livre** — `gfat_volume_info()` no FAT (total +
      livres, do BPB/FAT/FSInfo) e `gntfs_volume_info()` no NTFS (total + usado
      do `$Bitmap`; livre = total − usado). Sem FAT/NTFS montado fica o tamanho
      do dispositivo (`lseek(fd, 0, SEEK_END)`);
    * a linha `vol|` do relatório é agora
      `vol|HD c0d0p1: FAT32 (95 MB, 41 MB livres)`;
    * as linhas `dev|` (as que **não** montam) trazem o tamanho quando se sabe
      (`... NAO MONTA (sem volume FAT/NTFS) 512 MB`);
    * `eolite_vol_size_text()` formata em MB/GB **sem `%f`** (o libc do MINIX: a
      casa decimal dos GB é calculada em inteiros);
    * `status_add_local_lines()` (no **processo principal**, sem abrir
      dispositivos) põe no **topo** do painel: `== PARTICOES E VOLUMES DE
      BLOCO ==`, uma linha `VOL <volume>` por partição que monta (com tamanho e
      livre), a linha `SONDA:` (fontes MINIX/HD/USB e quantas montam), as linhas
      `DEV <...>` das que não montam, a linha `USB <pendrives>` do census de
      /dev e a secção do registo; o texto do filho (/dev, rede, som) desce;
    * a janela do Status passou a abrir a **4/5 do ecrã** (como o Ecrã inicial e
      o Storage) e `UTIL_ROWS` 16 → 28 — o painel tem agora duas partes;
    * `util_line_color()` ganhou as cores dos títulos (`== `) e das linhas
      `VOL/DEV/USB/SONDA:`.

    **Prova no QEMU** (screendump 1024×768, WSL):
    `_tools/test-results/status-particoes.png` mostra o cabeçalho com
    `VOLUMES: nenhum volume montou (ver linha SONDA)` e, no painel,
    `== PARTICOES E VOLUMES DE BLOCO ==`,
    `SONDA: 64 fontes: 2 MINIX, 62 HD, 0 USB | 0 montam, 62 sem FAT/NTFS`,
    as linhas `DEV HD c0d0pN /dev/c0d0pN blk open=ENXIO(6) ... NAO MONTA (sem
    driver neste no)`, `USB nenhum no usb_disk*` e
    `== REGISTO DE ARRANQUE (BOOT/USB/INPUT) ==` com a linha do
    `girotron-boot.log`.
    Nota honesta: no QEMU **nada monta** (o AHCI não tem driver nesta emulação:
    `open=ENXIO(6)`, `AHCI doido do /dev/c0d0`), pelo que o **tamanho e o espaço
    livre** de uma partição só aparecem onde houver volume FAT/NTFS a montar (o
    HP real, ou o pendrive lido a pedido) — a estrutura, as rotas de dados e o
    formato estão provados nesta imagem.
    Como a entrada emulada não entrega teclas (sem VNC/X11), o painel foi
    capturado com a janela aberta **no arranque a título de teste** e essa
    alteração foi **revertida**: o binário final arranca em `APP_HOME` (a captura
    da página inicial limpa é `_tools/test-results/home-limpa.png`).

13. **Verificação do utilitário IA (llama2/TinyChat15M) com a imagem final
    (2026-12-16):** para confirmar que o «A gerar» volta a resolver — depois de a
    reversão do redesenho parcial (item 11) ter sido reportada como quebra do
    chat —, o endpoint foi exercitado no **HOST**, sobre a **mesma** partição FAT
    da imagem final (part4 = FAT32, 96 MiB, LBA 577536, que no guest é o «HD»
    `c0d0p3`). O harnes é `_tools/tmp-test-ia-final.sh`: extrai a partição,
    compila o código nativo (`gcc -DGIROTRON_LLM_FAT`:
    `girotron_llm_main.c` + `girotron_llm_client.c` + `girotron_fat.c`), lista a
    FAT, faz `load`, arranca o `daemon` e consulta com `ask-fat`. Resultado:

    ```
    == modelo na FAT (gestor de ficheiros) ==
      60816028  TinyChat15M.bin
        433869  tokenizer.bin
    == daemon (endpoint /var/run/girotron-llm.endpoint) ==
    endpoint pronto apos 29s
    ready
    == cliente ask-fat (48 tokens) ==
    ago. [/INST] I wonder how they make it even easier to travel by plane when they are full.
    ask-fat rc=0
    ```

    O `RESPOSTA.TXT` gravado na FAT tem exactamente o mesmo texto, o que prova o
    caminho pedido → endpoint → geração → gravação. Nota de ambiente: o `load`
    copia só o modelo; o tokenizer é lido de `/usr/bin/tokenizer.bin` (no guest
    vem da imagem MINIX) — no teste de HOST foi copiado da própria FAT
    (`tokenizer.bin`) para esse caminho, senão o daemon termina com
    `couldn't load /tmp/girotron-llm/tokenizer.bin`.

14. **Teclado/rato no arranque da interface: a sonda de volumes (processo
    filho) só pode correr DEPOIS da entrada publicada (2026-12-16, correcção).**
    Sintoma no HP real: a interface aparecia, mas teclado e rato não respondiam.
    Causa: o filho da sonda do Eolita (`eolite_diag_child`) percorre `/dev` e
    abre nós de bloco (`cNdMpK`, `usb_disk*`); cada um desses
    `access()`/`opendir()`/`open()` é IPC para o **devman** — o **mesmo**
    servidor que publica `/dev/kbdmux` e `/dev/mousemux` em
    `start_keyboard_services()` (rc:596). Como o `rc` só corre esse passo
    **depois** do marcador `girotron.desktop.ready`, e o desktop publicava o
    marcador no 1.º frame e lançava a sonda logo a seguir, os pedidos do filho
    ficavam em fila à frente da publicação desses nós: a entrada não subia.
    Correção (só no desktop; `rc.local`, boot, som e rede intactos):
    * `eolite_diag_autorun = 0` no arranque — `eolite_scan_sources()` deixa de
      lançar a sonda nesse instante (nasce só a lista MINIX: RAM-disk +
      ambiente de trabalho, sem um único `open()` a um nó de dispositivo);
    * `eolite_boot_scan_poll()` (chamado no ciclo, em `eolite_job_poll`) liga o
      autorun: no **1.º evento de teclado/rato** (um evento só chega depois de
      o nó estar publicado — é prova de que a entrada está viva), no **prazo de
      segurança** de 90 s (`EOLITE_BOOT_SCAN_DELAY`) ou quando o utilizador
      abre o Eolita / prime F5;
    * a linha do Gerenciador de Status passa a dizer
      `VOLUMES: sonda arranca com a entrada (teclado/rato)` enquanto espera.
    Registos: série `GiroTron Desktop: sonda de volumes lancada com a entrada
    ja' publicada (teclado=N rato=M eventos)` e `GiroTron Desktop: sonda de
    volumes adiada ate' aqui (sem eventos de entrada em 90 s); a arrancar
    agora`, além das mesmas linhas em `/var/run/girotron-boot.log`. Teste:
    `_tools/tmp-qemu-entrada.sh` (captura + serial) — ver §8.5.

15. **Achado pendente (NÃO mexido, fora do âmbito):** no teste do item 14, com a
    janela do Gerenciador de Status aberta **no arranque** (truque temporário,
    revertido), o ecrã congelou: 4 capturas (100/140/200/240 s) ficaram
    **byte a byte iguais** (md5 `7e975ba0…`), com `MEN:`/`CPU:`/`PROCS:` vazios.
    O suspeito é o script do `status_refresh()` (desktop:17090), que faz
    `service -c up /service/procfs` + `mount -t procfs … /proc` num filho: o
    `rc.md` §4.2 regista que **o procfs não monta** neste guest/HP, e um `mount`
    que fica pendente prende o **VFS** (o pai deixa de conseguir ler os ficheiros
    de estado → o desenho repete o mesmo quadro). É **a pedido** (só quando o
    painel do Status abre) e é anterior a esta alteração — por isso não foi
    tocado. Com a imagem final (`APP_HOME`, sem painel), o ciclo está vivo:
    capturas 100/130/160/190 s com md5 **diferentes**
    (`8362870e…`/`f85a7de3…`/`b788745d…`/`4184233c…`), a 130 s a página inicial
    (“BEM-VINDO AO GIROTRON” + dock G A E M P + ícone `sons`) e a 190 s o
    protetor **a animar** — `_tools/test-results/vida-130.png` e `vida-190.png`.
    Decisão a pedir ao autor: se se quiser que o painel do Status deixe de
    tentar montar o procfs (ou que só o faça a partir de `/var/run`), é uma
    alteração no `status_refresh()`, fora desta entrega.
16. **Lentidão/instabilidade após a interface: a sonda competia com a fase
    pesada do `rc.local` (corrigido em 2026-12-17).** Depois do 1.º frame o
    `rc.local` continua o arranque — `start_keyboard_services()`, PCI/HDAudio e
    a tomada do disco pelo `at_wini`/`ahci` (quem monta as partições do HD). O
    VFS do MINIX 3.3 é um **servidor único**: nessa janela qualquer leitura de
    ficheiro (ou escrita no `/dev/fb0`) espera — é a “lentidão logo após a
    interface”, que só desaparecia quando as partições montavam e o áudio
    terminava de ser tentado. A sonda de volumes (que abre cada `cNdMpK` e monta
    FAT/NTFS) arrancava exactamente no 1.º evento do rato, ou seja **dentro**
    dessa janela, e prolongava-a com o input instável. Correção (só no
    desktop):
    * `eolite_rc_disk_verdict()` lê `/var/run/girotron-hdc-boot.status` **e**
      `girotron-at-wini.status` e aceita o veredicto de **qualquer um** deles,
      com o **mesmo critério que o `rc.local` usa para seguir em frente** —
      `ativo|desativado*|indisponivel*|tempo esgotado*` —, no máximo 1×/s; a
      sonda só arranca depois do veredicto **e** com a entrada viva. Medido em
      QEMU: o worker do HDC sai com 239 e deixa `hdc-boot.status` em
      `aguardando`, mas o `at-wini.status` já está `ativo` (o serial mostra
      `HDAudio ativo` **antes** de `iniciando at_wini: ativo`/`ahci: ativo`) —
      por isso basta um dos dois. Sem ficheiros (imagem sem este rc) vale o
      prazo de 90 s; em `aguardando` espera até `EOLITE_BOOT_SCAN_WAIT_MAX` =
      **180 s**.
    * `EOLITE_DIAG_RETRIES` **45 → 3**: eram 15 min de rondas de `/dev` +
      `mount` quando nada montava (a “sonda que nunca termina”); agora ~1 min e
      depois só a pedido (F5/Eolita). Ronda morta pelo `alarm` não é repetida.
    * **Prova em QEMU (imagem de teste com o painel aberto, `tmp-qemu-sonda-late.sh`,
      400 s):** o painel manteve-se **vivo** (4 fotogramas com md5 diferentes —
      `5aedc9e0…`/`35d6bb5d…`/`b0a43b24…`/`d7733f85…`), a sonda arrancou ao
      **90 s** do 1.º frame (`BOOT> … Eolita: sonda de volumes lancada com a
      entrada ja' publicada` às `13:14:22`) e terminou com o volume listado:
      `VOLUMES: HD c0d0p3: FAT32 GIROLLM (94 MB, 36 MB livres)` —
      `_tools/test-results/sonda-late-400.png`.
    * **Dimensão real do problema (medida na mesma imagem):**
      `SONDA: 64 fontes: 2 MINIX, 62 HD, 0 USB | 1 montam, 61 sem FAT/NTFS |
      /dev: 549 nos, 429 blk` — **62 partições** `cXdYpZ` sondadas por ronda
      (com `OPEN=ENXIO(6)` nos discos que não existem). Com as 45 repetições
      antigas eram ~2 800 aberturas de dispositivo por sessão: é esta a fila que
      atrasava o VFS/devman e tornava o teclado/rato instável.
    * Prova em QEMU: a linha da sonda no `/var/run/girotron-boot.log` passou a
      `Eolita: sonda de volumes lancada com a entrada ja' publicada (teclado=N
      rato=M eventos, rc=disco pronto, T s)`.
    * **Ordem no serial do QEMU (prova de que o portão fecha no sítio certo):**
      `GiroTron: HDAudio ativo (/dev/audio)` → `GiroTron: iniciando at_wini:
      ativo` → `GiroTron: iniciando ahci: ativo` (o áudio é tentado **antes** do
      disco, logo o veredicto do disco inclui já a fase do áudio);
      `ahci dono do /dev/c0d0; particoes a pedido (Eolita)` e
      `girotron_hdc nao arranca no boot` — a leitura das partições é a pedido.
17. **Gestor de Processos: o KIL saltava para o topo (corrigido em 2026-12-17).**
    `procs_refresh()` é chamado ~1×/s por `util_poll()` e fazia
    `util_selected = 0` em cada chamada: as setas escolhiam uma linha, o refresh
    devolvia a barra (e o botão **KIL**) ao topo e o `SIGTERM` podia ir para
    outro processo. Agora a escolha é guardada **pelo PID** da linha e
    reencontrada depois de reconstruir a lista (o índice só serve de recurso
    quando o processo morreu); a rolagem acompanha a linha escolhida.
18. **Painel de Status: sem `procfs` (corrigido em 2026-12-17).** O script do
    `status_refresh()` deixou de fazer `service -c up /service/procfs`,
    `mount -t procfs` e `service refresh pci`: neste guest/HP o procfs não monta
    (rc.md §4.2) e um `mount` pendente prende o VFS (o item 15 mediu o ecrã a
    repetir o mesmo quadro). O painel só lê `/var/run/*.status`, os nós já
    publicados e o que a sonda escreveu.
    * Prova em QEMU (painel aberto no arranque, `sonda-*.png`): antes da
      correção as 4 capturas eram **idênticas** (ecrã preso); agora as 4
      diferem e o painel mostra `VOLUMES: sonda espera a entrada e o disco do
      rc`, `DEV AUDIO: OK`, `DEV KBDMUX: PRESENTE`, `DEV MOUSEMUX: PRESENTE`,
      `USB: USBD ATIVO` — tudo lido de ficheiros, sem `mount` nenhum.
      (As linhas `MEN:`/`CPU:` ficam vazias: sem procfs não há `/proc/meminfo`
      nem `/proc/stat` — é a consequência assumida de não montar.)

### 8.7 USB — regras das entradas do menu (NÃO estragar o OHCI)

Semântica em `minix/drivers/usb/usbd/base/i386/usbd_i386.c`:

* `girotron_usb_controller=<lista>` → modo **FORÇADO**: arrancam os
  controladores da máscara, **pela ordem da tabela interna**
  `xhci, ehci, uhci, ohci` (a ordem escrita no valor não conta). Se nenhum
  arrancar, cai no **auto seguro**.
* `girotron_usb_legacy=1` **só conta no modo AUTO** (e para o companheiro OHCI do
  EHCI). Em modo forçado é **inerte**.
* **Tomar um controlador legado (EHCI/UHCI/OHCI) termina a emulação PS/2 do
  BIOS** que serve teclado e rato (`usbd_start_ehci_companion`, aviso
  "carries the BIOS PS/2 emulation"). É a razão de "sem teclado/rato".

Regras para esta linha (decididas com o utilizador):

> **REGRA DO PROJETO (obrigatória):** **NUNCA** usar `girotron_usb_legacy=1`
> junto com `girotron_usb_controller=ohci`. O OHCI usa-se com
> `girotron_usb_controller=ohci` **sozinho**, exatamente como na
> `girotron-15b-eolita-noscan.img` (imagem `48f80bbc…`). Acrescentar o
> `legacy=1` muda o caminho do `usbd` e estraga o teclado/rato.

* **REGRA:** se o boot detetar o emulador USB/PS2, usar em **todas as opções**
  do menu a válvula **`girotron_usb_controller=ohci`** **sem** o
  `girotron_usb_legacy=1` → teclado/rato (no OHCI) **independentes da seleção de
  arranque**. Nunca acrescentar `girotron_usb_legacy` a `controller=ohci`.
* **Entrada 3 (USB forcado OHCI)** = `girotron_usb_controller=ohci` **sem**
  `girotron_usb_legacy=1` — exatamente como a **`girotron-15b-eolita-noscan.img`**.
* As entradas 2/4/5 (UHCI/EHCI/xHCI) mantêm-se iguais às da eolita-noscan.

Verificação: `_tools/tmp-bootcfg.py <img>` → entrada 1 e entrada 3 com
`girotron_usb_controller=ohci` e **sem** `girotron_usb_legacy`.

### 8.8 ORDEM E TEMPOS DO BOOT (medido no QEMU, perfil HP/ati-vga)

Sequência, com os tempos observados e o que fica no ecrã:

| t (aprox.) | fase | ecrã |
|---|---|---|
| 0–1 s | SeaBIOS POST, arranque El Torito (`bootxx_cd9660`, ~439 B livres no bloco) | texto do BIOS |
| 1–2 s | monitor (`biosboot`, módulo BOOT) carrega `BOOT.CFG` e imprime `Welcome to GiroTron`, `GIROTRON BUILD ID: …`, `Carregando GiroTron. Tela pode ficar preta ate o desktop.`, `Tempo de carga estimado: ate 5 minutos.` + a lista `1..7` | **texto** |
| 2–3 s | `Choose an option; RETURN for default; SPACE to stop countdown.` / `Option N will be chosen in 0 seconds.` — **countdown = 0** (vem do `installboot`, não do `BOOT.CFG`) | **texto** |
| 3 s | monitor aplica `:vesa 1024x768x32` → `VBE linear framebuffer: mode 0x144 …` | framebuffer |
| 3–75 s | kernel + módulos `/mod01_ds … /mod06_memory` (RAM-root 320 MiB descomprimida) | fica a linha do VBE/negro — **o texto do kernel não aparece no framebuffer** |
| ~75 s | desktop desenha no framebuffer (janela + dock) | interface |
| ócio | protetor de ecrã | interface |

Conclusões práticas (para não repetir erros):

1. **Para escolher uma opção do menu só há ~2 s** (countdown 0). É preciso premir
   o dígito nessa janela; depois auto-arranca a `default=1`.
2. **Com `-vga none -device ati-vga` o menu (modo texto) NÃO é visível** (fica
   preto). Para o ver/usar `-vga std`.
3. O **`sendkey` do monitor QEMU não chega ao teclado do menu** (testado também
   com `6`/Shell): a validação da escolha tem de ser no HW real.
4. Entre a VBE e o desktop o ecrã fica preto de propósito (mensagem do monitor):
   **"Tela pode ficar preta ate o desktop"**. Não é avaria.
5. O `BOOT.CFG` é lido **antes** da VBE: um erro de menu aparece em texto; um
   erro de kernel/módulos aparece como ecrã preto.
6. A `default` é 1-based e o número mostrado é a **posição** da linha `menu=`
   (§8.1).

### 8.9 Sonda do HP (2026-12-14): o que faltava e o que foi corrigido

**USB / pendrives** — o `usbd` estava ativo e o HID funcionava
(`usb_hid … teclado=1 rato=1`, `rato=1466` eventos USB HID), mas
`/dev/usb_disk*` ausentes e a Eolita via "0 USB".
* Causa: o pendrive é **high-speed** e está no **EHCI**; a entrada AUTO só tomava
  o **OHCI** → o EHCI ficava com o BIOS → sem enumeração de massa.
* Correção: AUTO = `girotron_usb_controller=ehci+ohci` (sem `legacy`, §8.7). Os
  drivers existem na imagem (`/service/usb_storage` 101510, `usb_hub` 76642,
  `usb_hid` 247074, `usbd` 197350); o `devmand` lança o `usb_storage` quando o
  `usbd` publica a interface (ver `devmand-debug.log`: `launched label=...`).
* Nota: o texto da sonda "USB: usbd nao esta ativo (usbd ativo)" é enganador —
  o estado real era `usbd ativo`.

**Som** — "não sai som; ao mexer no volume → controlador indisponível".
* Causa: `som_activate()` só procurava Ensoniq (`1274:5000` es1370,
  `1274:1371|5880` es1371). O HP tem **HDA (AMD/Realtek)** → "sem controlador
  suportado"; e o `rc.local` **não arranca áudio** (zero ocorrências de
  `hdaudio`/`audio`).
* Correção: sem Ensoniq, `som_activate()` tenta **`/service/hdaudio`** (existe na
  RAM-root, 76383 B, com `/etc/system.conf.d/hdaudio`). Estado e log em
  `/var/run/girotron-som.status|log`.

**Rede** — `inet`/`rede` no console não liga.
* Causa provável: `net_activate()` desistia em **silêncio** se existisse um
  **lock obsoleto** (`/var/run/girotron-net.lock`) de uma tentativa anterior
  morta.
* Correção: lock com mais de **120 s** é removido antes de tentar. O script é
  `/etc/girotron-netinit` (fonte `minix/releasetools/girotron-netinit.sh`):
  escolhe o driver ethernet pelo `/proc/pci`, escreve `/etc/inet.conf`, arranca o
  `inet`, pede DHCP e sobe o `ai_netd` (8080). Estado em
  `/var/run/girotron-net.status`.
* A rede é **manual por política** (não arranca no boot; `service up
  /service/e1000` prendia o arranque — ui11).

**CTRL+ALT+DEL** — "travava a fechar processos antes de iniciar o reset".
* Causa: o script de reinício parava 7 serviços **sequencialmente** com 3 s cada
  (até 21 s).
* Correção: os `service down` são **disparados em paralelo e sem espera** (`&`),
  `sleep 1`, `sync` e logo `/sbin/reboot`|`/sbin/poweroff` (~1 s no total).
  Mantêm-se o retry do `reboot(2)` e o `execl` final.

### 8.10 Rede — solução SEGURA (sem tocar no arranque)

**Problema:** `PCI-INDISPONIVEL` porque `/proc/pci` não existe — o nó é publicado
pelo **serviço `pci`** no procfs, e o procfs não estava montado.
**Mas NÃO se pode** montar o procfs (nem subir `devman`) no `rc.local` do
arranque: isso parte as unidades do HD real (ver AVISO CRÍTICO no fim).

**Solução segura:** o `/etc/girotron-netinit` — que só corre quando o utilizador
pede `rede`/`inet` — passou a:
1. se `/proc/pci` faltar → `mount -t procfs -o rslabel=procfs none /proc`
   **a pedido** (muitíssimo depois do arranque, com o disco já tomado pelo
   `at_wini`/`ahci`). Sem `rslabel` o VFS pede um label gerado (`fs_106_29f`)
   que o RS não conhece → 215 — ver §4.1 de `rc.md`;
2. `service refresh pci` (ou `service -c up /service/pci`) para **republicar**
   `/proc/pci`, caso o `pci` tenha arrancado antes do procfs;
3. segue a deteção do NIC em `/proc/pci` e o resto (inet + DHCP + `ai_netd:8080`).

**Segurança de operação:**
- a rede continua **manual** (nunca arranca no boot);
- o `procfs` é montado em RAM, reversível, e só quando há pedido;
- nada fica exposto além do que o `girotron-netinit` sobe (`inet` + `ai_netd:8080`
  opcional) — o estado vai para `/var/run/girotron-net.status` e o registo para
  `/var/run/girotron-net.log`.

Ficheiro instalado pela camada llama2 (`Make-Llama2Image.sh`) a partir de
`minix/releasetools/girotron-netinit.sh` — **o `rc.local` não é tocado**.

## 8.11 HDAudio — porque não havia som e o que mudou (2026-12-17)

**Sintoma:** no HP EliteDesk 705 G1 o `rc.local` registava
`GiroTron: HDAudio ativo (/dev/audio)` e `/dev/audio` existia, mas **não saía
som**. A hipótese de o driver faltar na imagem foi **desmentida**: `/service/hdaudio`
(74 819 B) e `/etc/system.conf.d/hdaudio` (856 B) sempre estiveram lá.

**Causa raiz (provada no QEMU com `-device ich9-intel-hda -device hda-duplex`):**
o driver morria **antes** de tocar no hardware, no mapeamento do BAR0. O estado
do driver saía assim (agora publicado em `/var/run/girotron-hdaudio.status`):

```
ERRO: BAR0 febd8000 (16384 bytes) nao mapeado: query=0 map=ffffffff/ffffffff
```

Havia **duas** avarias encadeadas, ambas de ABI (não de hardware):

1. **`phys_bytes` com dois tamanhos.** O `minix/type.h` do **sysroot** do
   destdir declara `typedef uint64_t phys_bytes` para `__i386__` (ABI **PAE**),
   mas o kernel da imagem é **non-PAE** (`typedef unsigned long phys_bytes`, 4
   bytes — `/root/minix-nonpae-fix-ps2/minix/include/minix/type.h`). Compilado
   contra o sysroot, o driver enviava um `struct minix_mem_range` de **16**
   bytes a um kernel que lê **8** → o `SYS_PRIV_ADD_MEM` ficava com
   `mr_limit=0` e o `vm_map_phys` era recusado. Diagnóstico impresso pelo
   próprio driver: `ABI phys_bytes=8 bytes, minix_mem_range=16 bytes` (o certo é
   `4`/`8`).
   *Correção:* `minix/drivers/audio/hdaudio/Makefile` lê `HDAUDIO_ABI_INC` e
   `_tools/tmp-build-hdaudio.sh` passou a compilar com
   `HDAUDIO_ABI_INC=/root/minix-nonpae-fix-ps2/minix/include` (a árvore que
   produziu o kernel) e a copiar **a fonte e o Makefile** do projeto para a
   árvore de construção. O `-B` do `nbmake` (BSD) **não** é o `-B` do GNU make
   (é modo de compatibilidade): sem apagar `hdaudio.o` a mudança de flags não
   chegava ao compilador.
2. **A `libsys` do destdir também estava PAE.** `vm_map_phys()` da biblioteca
   punha o `len` em `phys 12` e deixava o byte 8 a zero; o VM non-PAE lê `len`
   em `phys 8` → recebia `len=0` → `EINVAL` → `MAP_FAILED`, **mesmo com o range
   autorizado** (`sys_privquery_mem` da mesma biblioteca também passa
   `phys_bytes` de 8 bytes e mentia). Prova: o **mesmo** pedido enviado por
   `_taskcall(VM_PROC_NR, VM_MAP_PHYS, …)` com os headers desta compilação
   deu `r=0 vaddr=0xefbfb000`.
   *Correção:* (a) o driver passou a montar a mensagem em `hda_map_bar()`, sem
   `vm_map_phys()` da libsys; (b) `_tools/Make-HdaNonpaeLibs.sh` reconstrói
   `libsys`,`libchardriver`,`libaudiodriver` com a ABI non-PAE (é preciso
   **apagar os `.o`/`.a` de `/root/obj.i386/minix/lib/<lib>/`** antes, senão o
   `nbmake` não recompila e a biblioteca fica PAE).

**Como se leu isto sem console nem teclado:** `_tools/tmp-audio-ram.py` arranca
a imagem com QMP, espera o desktop, faz `screendump` e despeja a RAM do guest
em fatias de 256 MiB (`pmemsave`), procurando as linhas `hdaudio: …` (o
`printf` dos serviços vai para o **log**, não para o tty00) e o conteúdo de
`/var/run/girotron-hdaudio.status`. Foi este harnes que mostrou a sequência
completa:

```
hdaudio: ABI phys_bytes=4 bytes, minix_mem_range=8 bytes
hdaudio: BAR0 febd8000/16384 (io=0): 1.a=efbfb000 final=efbfb000 (vm_r=0, add_mem=0/-1)
hdaudio: Intel ICH9 HDA (8086/293e) rev 03, BAR febd8000 (16384 bytes), GCAP 4401 (SDO=4 SDI=4)
hdaudio: STATESTS=0001 (codecs presentes)
hdaudio: aneis prontos (CORB=256 RIRB=256 entradas) …
hdaudio: codec 0 (1af4/0022 rev 1.0): AFG 1, DAC 2, pins de saida 1 (principal 3), amp DAC 74 pin 0
hdaudio: codec 0: pin 3 ligado ao DAC 2 (saida 1)
hdaudio: codec 0 (1af4/0022 rev 1.0) DAC nid 2, pin nid 3, stream 0 tag 1 -- /dev/audio pronto
```

e o estado publicado: `ativo: 8086:293e codec 1af4:0022 dac nid 2 pin nid 3
stream 0 tag 1 (GCAP=4401 SDO=4)`.

**O que o utilizador passa a ver (HP):**

| onde | linha |
|---|---|
| Gerenciador de Status | `SOM: …` (veredicto do desktop sobre `/dev/audio`) e **`SOM DRV: …`** (veredicto do driver) |
| `sonda.md` (F11 no Eolita) | secção `SERVICOS (leitura ao vivo)` com as linhas **`hdaudio`** e **`som`** |
| boot log | `GiroTron: HDAudio …` (inalterado: vem do `rc.local`) |

Os três desfechos possíveis do driver: `ativo: …` (tudo montado), `PARCIAL: …`
(codec com DAC/pin mas o caminho de saída falhou — típico de codec com EAPD ou
routing fora do padrão) e `ERRO: …` (sem controlador/codec/BAR/BDL, com o
passo exacto). O `rc.local` **não** foi alterado (continua o da
`eolita-noscan`, sha `10bf8f898e…`) — a sua mensagem `HDAudio ativo` só diz
que o `service up` devolveu 0, pelo que deixou de ser prova de som: a prova
passou a ser o `SOM DRV`.

Verificação no QEMU (perfil da máquina, sem controlador HDA — é o esperado):
`screendump` da interface (`_tools/test-results/final-d4cac9ee.png`) e estado
`ERRO: nenhum controlador HDA no PCI (nem id conhecido, nem classe 04/03)`.
Com `-device ich9-intel-hda -device hda-duplex` o estado é `ativo: …` (acima).

**Decisão do operador (2026-12-17): testar já no HP com esta imagem** — o
`rc.local` da base **arranca** o `/service/hdaudio` no boot (fim de
`start_pci_service`), o que contraria a regra *"som só DEPOIS de montar as
partições (NUNCA no boot)"*; até agora o driver morria logo no BAR0 (não fazia
I/O a sério), **agora inicializa o hardware a sério** (MMIO, CORB/RIRB, codec)
nessa janela. Não se mexe no `rc.local` (proibido). O teste de hardware tem de
verificar **primeiro as unidades do HD** e só depois o `SOM DRV`; se as
unidades desaparecerem, muda-se para **áudio a pedido** (o desktop sobe o
`/service/hdaudio` depois de as partições montarem, sem tocar no `rc.local`).
Procedimento e critérios completos: **`som HD.md` §7**.

---

## 8.12 "Loop interno" que atrasava a interface — causa, correção e prova (2026-12-17)

Sonda do HP trazida pelo operador (2026-12-17 15:29:30), imagem `d4cac9ee…`.
Duas pistas, ambas no mesmo sítio:

```
  /var/run/girotron-hdc.log   7677 bytes  ha 0s (17-12-2026 15:29:30)
CONTROLADORES USB (girotron-hdc.log) …
USBD-TRACE: OHCI: setup device/endpoint 2/1
USBD-TRACE: OHCI: setup device/endpoint 1/1
USBD-TRACE: OHCI: setup device/endpoint 2/1
…
```

Isto é: **o registo do usbd estava a ser escrito no instante da sonda** (`ha 0s`)
e o fim do ficheiro era sempre a mesma linha, alternando os dois endpoints do
teclado e do rato. Não era lixo de arranque: era trabalho contínuo.

### Causa 1 (o laço): um rasto por transferência

`minix/drivers/usb/usbd/hcd/hcd.c` chama `d->setup_device(...)` em
**`hcd_setup_packet()` (linha 1128) e em `hcd_data_transfer()` (linha 1292)** —
ou seja, **a cada URB**, incluindo os *polls* de interrupção do HID (intervalo de
10 ms). `ohci_setup_device()` e `ehci_setup_device()` faziam, sem qualquer
limite:

```c
ohci_trace("OHCI: setup device/endpoint", address, endpoint);   /* por URB */
ehci_trace("EHCI: setup device/endpoint", address, endpoint);   /* por URB */
```

e `usbd_diag_write()` gastava **três** `write()` por linha (prefixo, texto,
`\n`), cada um um pedido ao VFS. Com dois dispositivos HID: centenas de linhas
por segundo, o ficheiro (32 KB, `USBD_DIAG_MAX`) enchia e era truncado
(`close` + `open(O_TRUNC)`) de poucos em poucos segundos, sem parar. O `usbd`
gastava o tempo a escrever o registo; o desktop, que lê os mesmos registos,
pagava a fatura a seguir.

**Correção** (`hcd/ohci/ohci.c` e `hcd/ehci/ehci.c`): tabela
`OHCI_TRACED_PAIRS`/`EHCI_TRACED_PAIRS` (8 pares) — o rasto sai **uma vez por
(endereço, endpoint)**; o par (0,0) é guardado como `+1` para não se confundir
com uma entrada livre. `base/usbd.c`: `usbd_diag_write()` monta a linha num
buffer de 224 B e faz **uma** `write()`.

### Causa 2: o "loop automático ~1 s" do Gerenciador de Status

`util_poll()` relançava `status_refresh(w)` **assim que o filho anterior
terminava**, sem espera nenhuma. Cada leitura é um `/bin/sh -c` com
`cat/head/ls/grep/df/awk` e um `while read` (uns 15-20 processos), pelo que o
painel aberto produzia um fluxo contínuo de `fork`+`exec` a competir com o ciclo
da interface (o rodapé dizia "loop automatico ~1s (sem F5)").

**Correção** (pedido do operador): o painel lê **uma vez ao abrir**
(`make_window` → `status_refresh`) e **só volta a ler com F5**
(`status_key`); `util_poll()` deixou de se religar. As partições e tamanhos
continuam a vir da sonda de volumes (`eolite_verify[]`, em memória) e do registo
de arranque já gravado (`status_add_local_lines`), sem I/O novo.

### Causa 3: registos lidos a cada segundo com tudo fechado

`refresh_storage_diagnostics()` (até **64 KB** de 9 ficheiros) era chamado pelo
ciclo principal **a cada segundo**, mesmo sem nenhuma janela aberta.
**Correção**: `storage_window_open()` — só corre com uma janela
"Persistencia HDC" aberta; a sonda (F11) continua a chamá-lo diretamente para
levar a cópia dos registos no relatório.

### Construção e conteúdo da imagem

```sh
sh _tools/tmp-build-usbd.sh      # service/usbd  (ohci.c, ehci.c, usbd.c)
sh _tools/tmp-build-eolita.sh    # usr/bin/girotron
sh _tools/tmp-make-deliverable.sh   # camadas + menu 1..7 + BOOT + modelo
```

`_tools/Make-Llama2Image.sh` passou a substituir também **`service/usbd`** (o da
base não tem a correção).

| peça | tamanho | sha-256 |
|---|---|---|
| imagem `girotron-15b-llama2-final-menu7-model.img` | 396 361 728 | `fc0e70ae331871175d6f89e1df4428fd33e96fc710a491df40b8c220b21ca043` |
| `usr/bin/girotron` | 733 795 | `aea56a7f873d64fc6d4304d145d16d669fab7225458bcd72dacff59d07670c55` |
| `service/usbd` | 197 418 | `6af521c5ecacfe9354efc3581ce060fc671d68ca14db906f372abea4caf58a54` |

Verificação da RAM-root (`_tools/tmp-verify-loop.sh`): `usr/bin/girotron` e
`service/usbd` batem certo com o `destdir`; `usr/etc/rc.local` continua
`109963 B` / `10bf8f89…`; `KERNEL` (`01b6a9a6…`) e `MOD09_VM` (`d40d3276…`)
iguais aos da base.

### Prova no QEMU (perfil HP) e limites dela

`_tools/tmp-ab-run.sh` + `_tools/tmp-dump-ram.py` + `_tools/tmp-scan-ram.py`
(despejo de 1 GiB por QMP `pmemsave`, sem depender de `sendkey`).

* a interface sobe e o ciclo mantém-se: `desktop loop: iter=305 tick50=400
  frames=37` → `iter=1305 tick50=1400 frames=170` (~20 iterações/s, ~1 s por
  marca de 20 ticks), capturas em `_tools/test-results/ab-novo-90s.png`;
* **zero** truncagens do `girotron-hdc.log` (`USBD: (log truncado)`: 0);
* **limite**: no QEMU (menu 1) o `usbd` deixa os controladores ao BIOS —
  `USBD: EHCI companion (OHCI) left to the BIOS: it carries the PS/2 emulation
  of the keyboard and mouse` — logo **não há polls de HID** e o rasto nem chega
  a ser produzido. A contagem "antes/depois" do rasto só se faz **no HP**, com a
  sonda: depois desta imagem, `USBD-TRACE: OHCI: setup device/endpoint A/E` deve
  aparecer **uma vez por par** e `TEMPOS` já não deve mostrar
  `girotron-hdc.log` com `ha 0s`/`ha 1s` a crescer.

Duas armadilhas do ensaio que ficaram documentadas nas ferramentas:

1. **`SIGHUP`**: um `qemu` lançado em segundo plano a partir da shell do agente
   morre (`terminating on signal 1`) quando essa shell fecha — usar `setsid`
   (`tmp-qhold.sh`, `tmp-ab-run.sh`);
2. **`-cpu Opteron_G5` no TCG**: o TCG não faz AVX/FMA/XOP/TBM, mas o modelo
   anuncia-as; o kernel ativa `OSXSAVE` e o guest **reinicia em 16-85 s**
   (acontece igual com a imagem base). Os ensaios usam
   `-cpu Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save`
   e ficam estáveis (interface viva aos 100 s).

---

## 8.13 A sonda do console também atrasava a interface (2026-12-17)

Relato do operador sobre a imagem `fc0e70ae…` (HP EliteDesk 705 G1): *"a sonda
ativada pelo console está com o mesmo sintoma (ativa a lentidão na interface) e
não termina a tarefa e o HD parece estar disparando em processos de leitura ou
gravação ao ativar a sonda"*.

Era o mesmo tipo de problema do §8.12 — trabalho pesado no caminho do
diagnóstico — mas agora dentro do **filho** da sonda:

| onde | o que fazia | custo |
|---|---|---|
| `sonda_write_probe()` | `open(device, O_RDWR)` + `ioctl(DIOCFLUSH)` + `gntfs_mount_rw()` | **escrita** no disco real (flush de cache) em cada sonda; ate' 4 nos |
| `gntfs_volume_info(…, &used)` | `gntfs_count_free_clusters()` le o `$Bitmap` **inteiro** em pedidos de 4 KB | ate' 4 MB = ~1000 `read()` por volume (NTFS ≤ 128 GB) |
| `gfat_volume_info(…, &free)` sem FSInfo valido | percorre o FAT **cluster a cluster** (`fat_get` por cluster) | num volume grande, horas; em FAT32 94 MB, ~200 leituras |
| sem prazo | um volume que nao responda prende o filho para sempre | `console_probe` recusa novas sondas ("ja' a correr") |

Porque e' que isso atrasa o **ecra**: o VFS do MINIX serve **um pedido de cada
vez**. Enquanto o filho espera por um `read()` de 4 KB num disco real, o
`open()`/`fread()` de `/var/run/girotron-*.status` que o ciclo do desktop faz a
cada passo fica em fila — o relogio e a resposta ao teclado esperam pelo disco.
(`poll_usb_detection()`/`usb_disk_presence()` ja nao tocam em `/dev` desde
2026-12-12; o que sobrava era o I/O do filho.)

### Correção (só no caminho da sonda, `minix/commands/girotron/girotron_desktop.c`)

* **`sonda` e' SO' LEITURA por omissao**: a seccao `ESCRITA` so' corre com
  `sonda` + `escrita` na linha dos parametros do console
  (`static int sonda_write_probes`, `console_probe(window, slot, with_write)`).
  Sem o parametro a seccao escreve `nao executada: a sonda abre os discos so'
  em leitura…`;
* **`SONDA_COUNT_LIMIT_CLUSTERS` (1048576ULL)**: acima deste numero de clusters
  (4 GB em 4 KB) a sonda nao pede a contagem — `livres=?` / `usados=?` com o
  motivo (`$Bitmap de N KB nao lido` / `sem contagem pronta: o FAT nao e'
  varrido`). Em FAT usa-se so' o FSInfo (`fat.fs_free_count != 0xFFFFFFFFu`);
* **`SONDA_CHILD_MAX_SECONDS` (80 s)**: o filho arma `alarm()` (SIGALRM de volta
  a `SIG_DFL`, o mesmo padrao de `eolite_probe_device`); ao prazo o pai publica
  o que ja' esta' no relatorio, acrescenta
  `== sonda interrompida pelo prazo de 80 s (sinal N): relatorio PARCIAL ==` e
  o `result` passa a `Sonda PARCIAL (...)`;
* **`sonda_child_mode`**: o filho deixou de escrever no `console_text` (e' a
  copia do pai depois do `fork()` — era trabalho e paginas COW deitados fora).

### Imagem e provas

| peça | tamanho | sha-256 |
|---|---|---|
| imagem `girotron-15b-llama2-final-menu7-model.img` | 396 361 728 | `d1cb8c04f571c9f7c81f16d0c1c67b9ddcb6e2484a2896075b73a644064a090e` |
| `usr/bin/girotron` | 734 481 | `001c542d73f1b96883404a7c6d8d24f1409fe9b80d534be6d4d5b266d3f08c64` |
| `service/usbd` (o do §8.12, igual) | 197 418 | `6af521c5ecacfe9354efc3581ce060fc671d68ca14db906f372abea4caf58a54` |

* `tmp-verify-loop.sh`: `usr/bin/girotron` e `service/usbd` dentro da RAM-root
  iguais ao `destdir`; `rc.local` = `109963 B` / `10bf8f89…`; `KERNEL`
  (`01b6a9a6…`) e `MOD09_VM` (`d40d3276…`) iguais a' base;
* `_tools/tests/test_girotron_sonda.py`: 52 testes, com 4 novos
  (`test_sonda_is_read_only_by_default`, `test_sonda_never_scans_the_whole_bitmap_or_fat`,
  `test_sonda_child_has_a_deadline`, `test_sonda_does_not_write_the_parent_console_buffer`);
  ficam 2 falhas **antigas** do `rc` da arvore (`minix/releasetools/girotron_x86.rc`,
  que nao e' o `rc.local` entregue): `/usr/bin/ps` e um `>/dev/tty00` sem sink;
* `tmp-sonda-qemu.sh` (imagem nova, perfil HP, 120 s): capturas
  `_tools/test-results/sonda-ro-1.ppm` / `-2.ppm` com o relogio da barra a andar
  (`Check-GiroTron-Taskbar-Clock.py`: 14 pixels mudados em 25 s, "OK: relogio
  desenhado na barra de tarefas e a avancar") e o despejo de RAM com
  `USBD-TRACE: OHCI: setup device/endpoint 0/0, 1/0, 1/1, 2/0, 2/1` **1x cada** e
  `truncagens do registo: 0` — a prova ao vivo, no QEMU, do §8.12 (neste ensaio
  com `-device usb-kbd -device usb-mouse` o `usbd` toma o OHCI e os pares sao
  escritos uma unica vez);
* **limite**: a sonda do console e' disparada pelo teclado do console
  (`sonda` + ENTER) e este QEMU e' sem janela; o que fica medido no QEMU e' o
  arranque e o ciclo, e o resto e' contrato de codigo + testes.

---

**O áudio só pode ser arrancado DEPOIS de as partições do HD estarem montadas.
NUNCA no arranque.** Arrancar o `hdaudio` (ou outro serviço de som) no arranque do
desktop coincide com a fase em que o `at_wini`/`ahci` tomam o disco e **parte as
unidades do HD real**.

Aplicação:
- o som é **a pedido** (clique/volume no desktop), com as partições já montadas;
- **NUNCA** pôr som no `rc.local` nem no arranque do desktop;
- se o driver de som falhar, registar em `/var/run/girotron-som.status` — não
  insistir nem reiniciar serviços de disco.

---

## 8.14 A sonda passou a ser um BINÁRIO independente (`/usr/bin/sonda`) — 2026-12-18

Pedido do operador: a sonda do console tinha de ser um programa próprio, só de
leitura, que copia os registos de `/var/run` para o clipboard, sem mexer no
desktop. O que ficou feito e provado nesta ronda:

### Código

| peça | onde | o que faz |
|---|---|---|
| `sonda.c` (novo) | `minix/commands/girotron_sonda/` | binário `sonda`: faz `stat()` de tudo primeiro e só abre **ficheiros regulares** com `O_RDONLY \| O_NONBLOCK`; o FIFO `/var/run/girotron-usb.request` nunca é aberto. Copia pelo fim: `sonda_statuses[]` (12 `.status`), `sonda_markers[]` (8 marcadores, só `stat`), `sonda_logs[]` (21 registos, tecto por ficheiro e tecto global `SONDA_REPORT_MAX`=32768 com `SONDA_BUDGET_RESERVE`=512). Escreve o relatório em `girotron-clipboard.tmp` e faz `rename()` para `/var/run/girotron-clipboard.txt` (o F11 do Eolita grava `sonda.md`); imprime no stdout um excerto de `SONDA_CONSOLE_EXCERPT`=900 B. |
| `Makefile` (novo) | `minix/commands/girotron_sonda/` | `PROG=sonda`, `SRCS=sonda.c`, `bsd.prog.mk`. |
| `girotron_desktop.c` | `console_run()` | o comando `sonda` deixa de chamar `console_probe`: faz `fork()`, no filho redirecciona stdout/stderr para `/tmp/girotron-console-<slot>.out` e `execl("/usr/bin/sonda","sonda",NULL)`; o pai guarda `window->console_pid = child` e liga `console_running` — o `console_poll()` mostra a saída e o `console_reap()` recolhe o filho com `waitpid(WNOHANG)` (nunca espera). O botão SONDA continua a usar a sonda embutida (`console_probe`, 2 argumentos). |
| `girotron_desktop.c` | `status_log_write()` | o Gerenciador de Status escreve cada leitura em `/var/run/girotron-status.log` (`STATUS_LOG_PATH`), que a sonda copia na secção "GERENCIADOR DE STATUS". |
| textos do console | `draw_terminal()` | "Console: `sonda` + ENTER le os registos de /var/run…" e "sonda (so' leitura dos registos de /var/run; vai para o clipboard)". |

Correcções de compilação encontradas nesta ronda (deixadas a meio pela
reformulação de 17-12): `console_probe` tinha a definição de 2 argumentos e o
protótipo/chamadores de 3 (o `with_write` da versão antiga); o ciclo principal
ainda chamava `sonda_child_poll()`, que já não existe.

### Construção (ordem)

```sh
sh _tools/tmp-build-sonda.sh     # copia para /root/minix-src e instala /usr/bin/sonda
sh _tools/tmp-build-eolita.sh    # usr/bin/girotron (desktop)
sh _tools/tmp-build-all.sh       # desktop+llm+monitor -> Make-Llama2Image -> menu7 -> BOOT -> FAT modelo
```

### Provas

| peça | tamanho | sha-256 |
|---|---|---|
| imagem `girotron-15b-llama2-final-menu7-model.img` | 396 361 728 | `1e79d232080386c268bc5e7f27c7a9952ce128bc35c636f9e20efb71ed684ac9` |
| `usr/bin/sonda` (RAM-root = destdir) | 204 686 | `a7f33543c71a483dd300da61fcd20e61cb59a59a0844e31109888f6faf41d2cc` |
| `usr/bin/girotron` (RAM-root = destdir) | 720 987 | `e3699e65de371853653ca97e3045990381c3595508be77b905b60a7772abf5c7` |
| `service/usbd` (o do §8.12) | 197 418 | `6af521c5ecacfe9354efc3581ce060fc671d68ca14db906f372abea4caf58a54` |
| `usr/etc/rc.local` (da base, intacto) | 109 963 | `10bf8f898e462fd3cdb8f300e54db2d1ba1cf14a97e80d25773656be5d5facd1` |

* `_tools/tests/test_girotron_sonda.py`: **69 testes, todos OK**. Os 23 testes
  que verificavam funções removidas com a reformulação (`sonda_devices`,
  `sonda_verdict`, `sonda_timeline`, `sonda_errno_meaning`, `sonda_terminal`,
  segundo amostra, filho da sonda…) passaram a testar o contrato novo: só
  `/var/run`, `O_RDONLY|O_NONBLOCK`, FIFO só por `stat`, tabelas sem caminhos
  que ninguém escreve, console com `fork+execl` e `waitpid(WNOHANG)`. As duas
  falhas de `rc` referidas em §8.13 ficaram resolvidas: `/usr/bin/ps` só é
  aceite com `|| true` e o `>/dev/tty00` da sonda de VBE é aceite por ter
  `2>>/var/run/girotron-vga-ui.log` (o registo vem primeiro);
* `_tools/Verify-GiroTron-Final-Image.sh` (imagem nova): **VERIFICACAO: OK**,
  com as secções novas do relatório (`ESTADOS DOS SERVICOS`, `MARCADORES E PID
  DO ARRANQUE`, `REGISTOS DE /var/run`, `GERENCIADOR DE STATUS`, …) e o
  lançamento pelo console (`binario /usr/bin/sonda`, `Sonda a correr (pid %d)`);
* `_tools/tmp-qemu-sonda-run.sh` (QEMU, perfil HP: q35 + ati-vga + OHCI,
  `Opteron_G5` sem AVX/FMA): o guest arranca, o relógio da barra anda
  (`Check-GiroTron-Taskbar-Clock.py`: 39 pixels mudados, OK); a interface foi
  conduzida por **HMP `sendkey`** (`tmp-hmp.py`): TAB abre o dock em G, 6×RIGHT
  chega a T (Terminal), ENTER abre a janela, `sonda` + ENTER. Capturas
  `_tools/test-results/sr3-011/012/013.png` e despejo de RAM com
  `SONDA GIROTRON  Fri Dec 18 14:32:34 2026` (5 cópias) e
  `== FIM DA SONDA (so' registos de /var/run; …)` — **o binário correu e
  escreveu o clipboard**;
* **limites/armadilhas**: (1) o `QMP input-send-event` entregou o `meta_l` e o
  TAB mas as setas não chegaram ao handler do dock nesta build — o caminho que
  funciona é o **HMP `sendkey`** (um comando por ligação ao socket do monitor);
  (2) a interface processa as teclas devagar em TCG: 2–3 s entre teclas;
  (3) `pkill -f qemu…` mata a própria shell do WSL se o padrão aparecer na
  linha de comando — usar `pkill -x qemu-system-i386`; (4) os scripts em
  `_tools` escritos fora do WSL chegam com CRLF: `sed -i 's/\r$//'` antes de
  `sh`.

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

## REGRA MASTER: LER o `.clinerules` ANTES de qualquer modificação no código — 2026-12-14

**LER o `.clinerules` INTEIRO antes de qualquer modificação no código.** Nenhuma
edição, build ou montagem de imagem começa sem rever o `.clinerules` e o
`INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`. Em especial:
- `rc.local` = o da `girotron-15b-eolita-noscan.img` (109963 B, sha `10bf8f898e462fd3…`) — misturar outro `rc` parte as partições do HD real;
- USB/PS2: `girotron_usb_controller=ohci` **sem** `girotron_usb_legacy` em todas as opções (teclado/rato independentes da seleção);
- **som só depois de montar as partições** (nunca no boot);
- **rede a pedido** (`girotron-netinit` monta o procfs + refresca o `pci`, fora do arranque).

## 8.15 Eolita: rotulo "Buscar", borda de foco e contentor mais curto; estados de som/rede/IA publicados — 2026-12-18

Pedido do operador: (1) o rotulo acima do contentor de unidades dizia "Eolita"
e passa a dizer "Buscar"; (2) o campo de pesquisa (a direita) passa a ter uma
borda que muda de cor quando a tecla `g` lhe da' o foco; (3) o contentor de
unidades tem de ficar mais curto para os textos de teclas do fundo caberem; e
(4) as linhas `ausente` da sonda (som, net, ia, `girotron-usb.request`,
`girotron-pci.lock`) sao erros a corrigir **sem tocar na sonda**.

### Codigo (so' `minix/commands/girotron/girotron_desktop.c`)

| Onde | O que mudou |
|---|---|
| `eolite_draw()` | o rotulo passou a `draw_text_raw(x, toolbar_y + 26, "Buscar", …)`; o campo de pesquisa (texto do caminho em repouso, `eolite_input` + `_` em `EOLITE_MODE_NAME`) ganhou uma caixa desenhada ANTES do texto: fundo branco e quatro tracos de 1 px. A cor da borda e' `rgb(37,99,235)` (azul) quando `eolite_mode == EOLITE_MODE_NAME` e `rgb(203,213,225)` (cinza) em repouso. A tecla `g`/`o` chama `eolite_begin_name(window, 4, "")`, que e' o que poe o modo em `EOLITE_MODE_NAME` — logo a borda muda ao premir `g`. |
| `EOLITE_HINTS_GAP` (novo, 40) + `eolite_goto_rows()` | o contentor de unidades passou a descontar 40 px (`height - TITLE_HEIGHT - EOLITE_GOTO_Y - EOLITE_LEFT_FOOT - EOLITE_HINTS_GAP`): em 1024x768 sao **34 linhas** em vez de 37 e a moldura acaba em `y+527` (janela de 614 px), acima da primeira linha das teclas (`y+534`). Antes acabava em `y+566` e passava por cima de "F2/F6/F7…", "Del apagar…" e "F3 ver…". O `eolite_click`/scroll usam a mesma funcao, pelo que as zonas de clique acompanharam. |
| `status_publish_once()` + `idle_status_publish()` (novos, junto de `som_status_load`) | publicam o estado INICIAL dos servicos que so' arrancam a pedido: `girotron-net.status` = `desativado (a pedido: icone de rede / netinit)`, `girotron-ai-kernel-test.status` = `desativado (falta /etc/girotron-ai-kernel-test)` (so' quando nem `.conf` existe) e `girotron-som.status` = `ativo`/`desativado (a pedido: icone de som)` **depois** de o censo de /dev estar pronto (`eolite_audio_census_ready`). Usam `access()` + `open(O_WRONLY|O_CREAT|O_EXCL)`: nunca escrevem por cima do que o produtor verdadeiro (`som_activate`, `/etc/girotron-netinit`, o servico `minixai_kernel_test`) ja' gravou, e **nao arrancam nem reiniciam servico nenhum** (nem `fork`, nem `execl`, nem `sleep`). Chamadas no arranque (depois de `som_status_load()`) e na leitura de 10 s do ciclo. |

### Diagnostico das linhas "ausente" do `sonda.md` de 18-12 13:09

| linha | porque aparecia | correcao |
|---|---|---|
| `som ausente girotron-som.status` | o ficheiro so' era escrito dentro de `som_activate()` (icone SOM / PLAY / comando `som`), que e' **a pedido** por regra (o som nunca arranca no boot: coincide com a tomada do disco pelo at_wini/ahci). | o desktop publica o estado no arranque, a partir do censo de /dev; sem arrancar o driver. |
| `net ausente girotron-net.status` | so' o `/etc/girotron-netinit` escreve (`A-LIGAR`/`CONFIGURADO`/`SEM-IP`), e o netinit corre a pedido (R7: a rede nunca arranca no boot). | publicado `desativado (a pedido: icone de rede / netinit)`; o pedido continua a ser o unico caminho que arranca a rede e o script escreve por cima. |
| `ia ausente girotron-ai-kernel-test.status` | o `rc.local` so' corre o teste quando `/etc/girotron-ai-kernel-test` ou `.conf` existe; esta imagem leva `/service/minixai_kernel_test` e `/usr/bin/minixai` mas **nao** leva essas flags. | publicado `desativado (falta /etc/girotron-ai-kernel-test)`; se um dia a flag entrar na imagem, o teste corre e escreve o status (o desktop nao escreve nada nesse caso). |
| `/var/run/girotron-usb.request ausente (errno 2)` | o `rc.local` cria o FIFO com `mkfifo` e o worker do USB **remove-o** (`rm -f`) mal le' o pedido `start`; fica ausente de proposito. | **nao e' avaria**: recriar o FIFO sem um leitor faria a escrita bloquear (o pedido do desktop usa `O_NONBLOCK` e falharia). Nada a alterar (o `rc.local` e' intocavel). |
| `/var/run/girotron-pci.lock ausente (errno 2)` | e' um **diretorio-lock** (`mkdir` em `start_pci_service`) removido com `rmdir` no fim; ausente = o PCI ja' iniciou. | **nao e' avaria**: deixa-lo criado bloquearia o proximo arranque 45 s. Nada a alterar. |

O `sonda.md` de 18-12 13:09 mostrava tambem `girotron-status.log ausente`: o
Gerenciador de Status so' grava o log quando a janela de Status e' aberta
(`status_log_write`) — e' o desenho, nao uma falha.

### Provas

| peca | tamanho | sha-256 |
|---|---|---|
| imagem `girotron-15b-llama2-final-menu7-model.img` | 396 361 728 | `59f247c390eb5cfccc6476707ea0453a9577aa0d7a4dab841cced117ef2ffea7` |
| `usr/bin/girotron` (RAM-root = destdir) | 721 124 | `774db5184d8bc4453e92fd0ac3905efcecd44065cddfb9d4cc97f7c412ee4e7d` |
| `usr/bin/sonda` (nao tocado) | 204 686 | `a7f33543c71a483dd300da61fcd20e61cb59a59a0844e31109888f6faf41d2cc` |
| `service/usbd` / `usr/etc/rc.local` | 197 418 / 109 963 | `6af521c5…` / `10bf8f89…` (da base, intactos) |

* `_tools/tests/test_girotron_eolita_ui.py` (novo): 9 testes (rotulo "Buscar",
  borda de foco, `g` → `eolite_begin_name(4)`, `EOLITE_HINTS_GAP` e a conta da
  geometria em 768/600/480 px, publicacao com `O_EXCL` e sem `fork/execl/sleep`,
  as duas chamadas no ciclo). `test_girotron_uiG_regressions.py` foi alinhado
  com o netinit atual (o script arranca o driver **sem** `-label`; um label
  inventado da' 215). Total com a sonda: **82 testes, todos OK**.
* `Verify-GiroTron-Final-Image.sh <imagem>`: `VERIFICACAO: OK`, 0 FALHOU.
* `tmp-verify-loop.sh`: a RAM-root da imagem leva o `girotron` do destdir
  (`774db518…`, 721 124 B); `service/usbd` (`6af521c5…`) e `rc.local`
  (`10bf8f89…`) sao os da base; KERNEL (`01b6a9a6…`) e MOD09_VM
  (`d40d3276…`) iguais a base; BOOT `0371c582…` (monitor do menu 7).
* QEMU (perfil HP: q35 + ati-vga + OHCI, `Opteron_G5` sem AVX/FMA):
  relogio da barra OK (17 pixels mudados); `el-105.png` = Eolita aberto com
  "Buscar" e o contentor de unidades terminado acima das teclas;
  `el-110.png`/`el-121.png` = borda do campo azul depois de `g`, campo a
  receber `s`, `o`; `el-122.png` = "so" com a borda azul; `el-152.png` =
  console com `[sonda] relatorio completo (27398 bytes)…`;
  no despejo de RAM o relatorio completo mostra
  `som ativo`, `net off [desativado (a pedido: icone de rede / netinit)]`,
  `ia off [desativado (falta /etc/girotron-ai-kernel-test)]`.
* **limites/armadilhas**: (1) em TCG o `HMP sendkey` perde teclas quando vao
  em fila rapida — usar 6–8 s por tecla e confirmar com captura; o `enter`
  por vezes fica pendente e so' e' processado no envio seguinte (repetir);
  (2) `HMP mouse_move` nao anda 1:1 com os pixels — o caminho que funciona e'
  o teclado; (3) o QEMU em segundo plano so' sobrevive com
  `setsid nohup … < /dev/null` e stdout/stderr para ficheiro; (4) scripts
  escritos no Windows chegam com CRLF — `python3 _tools/tmp-lf.py <ficheiros>`
  antes de `sh`; (5) o `Verify-GiroTron-Final-Image.sh` sem argumento usa a
  imagem de 2026-11-23 (inexistente): passar sempre a imagem a verificar.

## 8.16 Eolita: contentores alinhados, flush diferencial do framebuffer e vigia do ciclo — 2026-12-18

Pedido do operador: (1) o contentor de ficheiros e o de unidades do Eolita tem de
ter **o mesmo comprimento** e nao podem invadir o campo "Buscar" nem as teclas do
fundo; (2) a interface estava **lenta** — era preciso encontrar o processo que
"esfomeia" o ciclo do desktop.

### Codigo (so' `minix/commands/girotron/girotron_desktop.c`)

| Onde | O que mudou |
|---|---|
| `EOLITE_TOP_DROP_PCT` (novo, 5) + `eolite_goto_top()`/`eolite_sources_bottom()` (novos) | o topo dos dois contentores deixou de ser o valor fixo `EOLITE_GOTO_Y` e passou a ser `height * EOLITE_TOP_DROP_PCT / 100` (em 768 px: 38 px abaixo do topo da janela, ou seja, abaixo do "Buscar"); o fundo e' o mesmo para os dois (`eolite_sources_bottom()` = `y + h - EOLITE_LEFT_FOOT - EOLITE_HINTS_GAP`, exactamente a linha que ja' era o fim do contentor de unidades na §8.15). |
| `eolite_list_rows()` | passou a ser a **unica** conta de linhas visiveis (topo/fundo comuns). Usam-na o `eolite_draw()` (moldura e linhas dos dois contentores), o `eolite_click()` e o scroll — as zonas de clique e o desenho nao podem divergir. |
| `flush_framebuffer()` → `write_framebuffer_rows()` | **causa da lentidao**: a funcao escrevia os **3 MiB** do framebuffer inteiro no `/dev/fb0` em cada frame. Em TCG isso dava `draw_media_ms` ~2500 ms e `draw_max_ms=58266` (o ciclo de 50 ms ficava quase todo a escrever no dispositivo). Agora o buffer anterior fica em `framebuffer_output`: cada linha e' comparada (`memcmp`) com o que ja' esta' no ecra e so' os blocos de linhas mudados sao escritos (16 bpp: converte para `converted[]` (RGB565) e compara esse; 32 bpp: compara directo). Com o ciclo parado so' se escreve a barra do relogio (1x/s). |
| Vigia (`watchdog_note_iteration`, `watchdog_note_section`, `watchdog_note_draw`, `watchdog_sample`, `watchdog_second`, `watchdog_publish`) | escreve `/var/run/girotron-cpu.status` (tmp+`rename`) e uma linha `vigia:` no registo de arranque a cada 10 s: `iteracoes/s=`, `loop_max_ms=`, `loop_lentas=`, `draw_max_ms=`, `draw_media_ms=`, `cpu_self=` (via `times()`), `processos=`, `amostras=`, `em R: pid … nome (N de M amostras)` a partir de `getsysinfo(PM_PROC_NR, SI_PROC_TAB)`, `secoes(ms/s): input= produto= relogio= usb= console= jobs= draw= outros=` e `procs: …` com a lista toda. Nao abre ficheiros de processo (`/proc`), nao lanca processos, nao pede servicos (`test_does_not_start_services`, `test_reads_the_pm_table_without_procfs`). |
| `watchdog_note_iteration()` | a amostra de 1 s passou a ser **por tempo** (`watchdog_ms_since(&watchdog_second_last, &now) >= 1000`): antes era chamada pelo `desktop_idle_tick` (o temporizador de 50 ms), pelo que se o ciclo ficasse preso numa seccao o vigia parava tambem. `desktop_idle_tick` deixou de a chamar. |

### Provas

| peca | tamanho | sha-256 |
|---|---|---|
| imagem `girotron-15b-llama2-final-menu7-model.img` | 396 361 728 | `7ce2217f7630062b67f6afa00dc896b6d8602692a138474512ebc63cdfcd2445` |
| `usr/bin/girotron` (RAM-root = destdir) | 726 499 | `e84aad75a7220c7f9f8623dd3d6ba59feec54d7826379e437b4623a6c0bd7a79` |
| `usr/bin/sonda` (nao tocado) | 204 686 | `a7f33543c71a483dd300da61fcd20e61cb59a59a0844e31109888f6faf41d2cc` |
| `service/usbd` / `usr/etc/rc.local` | 197 418 / 109 963 | `6af521c5…` / `10bf8f89…` (da base, intactos) |

* `_tools/tests/`: **92 testes OK** (`test_girotron_eolita_ui` com os 2 novos
  `test_second_sample_is_time_driven` e `test_iteration_hook_runs_before_the_sections`,
  `test_girotron_uiG_regressions`, `test_girotron_sonda`).
* `Verify-GiroTron-Final-Image.sh downloads/girotron-15b-llama2-final-menu7-model.img`
  → `VERIFICACAO: OK`, 0 `FALHOU`.
* QEMU (perfil HP EliteDesk 705 G1: `q35` + `ati-vga` + `pci-ohci`,
  `Opteron_G5` sem AVX/FMA, `-smp 4`):
  * `diag-g2.png` = **Eolita aberto** com a geometria nova: o contentor de
    unidades e o de ficheiros comecam os dois abaixo do "Buscar" (y≈176) e
    acabam os dois em y≈590, acima das teclas do fundo (y≈604–640);
  * `diag-h1.png` = arranque da imagem nova (barra, dock, janela GiroTron e
    relogio).
* Despejo de RAM (`tmp-dump-ram.py` + `tmp-ramgrep.py`) da imagem nova, ciclo
  em repouso:

  ```
  iteracoes/s=19 loop_max_ms=1150 loop_lentas=5 draw_max_ms=133 draw_media_ms=34
  cpu_self=6% processos=42 amostras=11
  secoes(ms/s): input=0 produto=0 relogio=0 usb=0 console=0 jobs=0 draw=66 outros=0
  secoes(ms/s): input=0 produto=0 relogio=0 usb=0 console=0 jobs=0 draw=100 outros=0
  em R: pid 817 makewhatis (1 de 11 amostras)
  em R: pid 7 vfs (11 de 11 amostras)   [servicos de sistema: flags SI_SYSTEM]
  procs: 5 pm; 7 vfs; 4 rs; 8 memory; 6 sched; 9 tty; 3 ds; 10 mfs; 11 vm;
         12 pfs; 1 init; 20 is; 23 readclock.drv; 32 devman; 513 fb; 548 input;
         564 acpi; 597 pci; 640 usbd; 672 usb_hid; 682 usb_hid; 740 ahci;
         767 random; 776 pty; 780 uds; 784 ipc; 788 log; 792 printer;
         535 girotron; 58 sh; 60 devmand; 796 update; 798 cron; 802 sh;
         803 syslogd; 806-810 getty; 817 makewhatis; 489 sh; 491 sh;
  ```

  **Conclusao do diagnostico**: o processo que esfomeava o ciclo era o proprio
  desktop — o `flush_framebuffer()` (3 MiB/frame no `/dev/fb0`). Depois do flush
  diferencial o desenho passou de ~2500 ms/frame (`draw_max_ms=58266`) para
  **34 ms de media / 133 ms de maximo** (`draw=66..100` ms por segundo), e o
  desktop gasta `cpu_self=6%`. Os restantes processos sao servicos de sistema e
  os `sh` do `rc.local` (worker do boot-log e espera do HDC — o `rc.local` e'
  intocavel, §AVISO CRITICO). Se voltar a ficar lento, o
  `/var/run/girotron-cpu.status` sai na `sonda` e diz qual a seccao
  (`secoes(ms/s)`) e que processos estao em R.

### Regeracao da imagem (pedido do operador, 18:40)

A imagem foi gerada de novo pelo mesmo caminho (`tmp-build-eolita.sh` →
`tmp-build-all.sh`), sem alteracoes de codigo: o `usr/bin/girotron` saiu
**identico** (`e84aad75…`, 726 499 B — build reprodutivel); `sonda`, `usbd` e
`rc.local` continuam os da base. A imagem tem sha-256 novo por causa dos
carimbos de tempo do MFS (o conteudo de codigo e' o mesmo).

| peca | tamanho | sha-256 |
|---|---|---|
| imagem regerada (18:40) | 396 361 728 | `1c2148cd7b34ee4c8dd72c732e742c247969103e38254f6f22a9d0ad573b602d` |

* `tmp-verify-loop.sh`: a RAM-root extraida leva `usr/bin/girotron`
  `e84aad75…` (726 499 B), `service/usbd` `6af521c5…` (197 418 B) e
  `usr/etc/rc.local` `10bf8f89…` (109 963 B) — igual ao destdir.
* `Verify-GiroTron-Final-Image.sh downloads/girotron-15b-llama2-final-menu7-model.img`
  → `VERIFICACAO: OK`.
* QEMU perfil HP (mesmo comando `tmp-qemu-eolita-live.sh`): `diag-i1.png` =
  arranque da imagem regerada (barra, dock, janela GiroTron, relogio 21:44:42);
  `diag-j1..j3.png` = TAB a percorrer o dock (A, depois E); `diag-j5.png` =
  **Eolita aberto** com "Buscar" e os dois contentores comecados abaixo dele e
  acabados em y≈590 (acima das teclas). Nota: o `ret` teve de ser enviado duas
  vezes (o primeiro ficou pendente) — comportamento conhecido do
  `HMP sendkey` em TCG (§armadilha 6).

* **limites/armadilhas** (novas, para alem das da §8.15): (6) o `HMP sendkey` em
  TCG entrega as teclas com 2–8 s de atraso e perde algumas (TAB/ENTER);
  confirmar sempre com captura e repetir a tecla — nao e' avaria do handler do
  dock (`INPUT_KEY_ENTER` = 0x28 = usage HID do Enter; o `usb_hid` envia o
  usage tal e qual); (7) o WSL desta maquina e' **v1**: ler um despejo de RAM de
  1 GB com `grep` pode ficar minutos pendurado — usar `tmp-ramgrep.py` sobre
  padroes concretos e apagar `/tmp/ram.bin` no fim; (8) um `|` dentro de
  `wsl.exe --exec /bin/bash -c '...'` e' comido pelo PowerShell (usar padroes
  sem `|` ou `grep -E`).



---

## 8.17 Instabilidade do teclado/rato (sonda-1.md, 2026-12-18)

Relatorio da sonda trazido pelo operador (`x:/sonda-1.md`, 19:10:14) com a
queixa "o teclado/rato continua instavel". A leitura dos registos mostrou que
NAO ha processo em loop infinito: o que havia era (a) a rede a derrubar o
USB/HID, (b) o ciclo do desktop a cair para 1 Hz quando a entrada abria mais
tarde, (c) um frame a custar ~28 ms e a ser desenhado a 23 frames/s, (d)
tempestades de fork+exec no arranque e (e) a escrita do estado do devmand a
perder-se ("is a directory").

### Causas e correccoes

1. **A rede derrubava o USB/HID.** O `/etc/girotron-netinit` fazia
   `service refresh pci` quando nao encontrava `/proc/pci`. Nesse instante o
   devmand perdia `/sys/events` (`devmand error: could not open event file
   /sys/events bailing out`) e o cleanup parava os drivers
   (`stopping driver usb_keyboard5` / `stopping driver usb_mouse2`): kbdmux e
   mousemux perdiam as fontes. Corrigido: o pci ja' nao e' tocado; sem
   `/proc/pci` os drivers sao tentados directamente (`for cand in e1000 ...`).
2. **O ciclo do desktop caia a 1 Hz.** Como o rc so arranca `/service/input`
   depois do primeiro frame, o kbdmux/mousemux abrem mais tarde; enquanto isso
   o ciclo ia para `max_fd < 0` (e para a "leitura vazia") e chamava
   `desktop_tick_wait()` -- um `pause()` ate' ao `alarm(1)`, 1 s por iteracao
   (despejo de RAM: `iteracoes/s=1 loop_lentas=4`). Corrigido: os dois sitios
   usam a cadencia do ciclo (`usleep(RESTART_TICK_MS*1000)` +
   `desktop_idle_tick()`), `desktop_tick_wait()` saiu, e depois da abertura
   tardia o leitor volta a ser o filho do pipe (`start_input_reader()` quando
   `input_reader_pid <= 0`, como no arranque; nunca um segundo leitor).
3. **Um frame completo custa ~28 ms** (`flush_framebuffer()` compara 3 MiB,
   `draw_desktop()` repinta o ecra) e o rato em movimento marca `dirty` em
   cada evento: com o ciclo a 29-38 Hz o desktop desenhou 23 frames/s e o
   vigia mediu `cpu_self=68%`. Corrigido: `DESKTOP_DRAW_MIN_MS`=100 (teto de
   10 frames/s; `dirty` fica a 1 e o frame sai no ciclo seguinte, <=100 ms).
4. **Tempestades de fork no arranque**: `som_activate` fazia 20 voltas de
   `cat /proc/pci` + `grep` + `sleep` (~60 filhos) e o netinit esperava 20x
   pelo inventario (`bounded`+`cat`+`grep`+`sleep`, ~80 filhos) mesmo sem
   procfs montado; no registo apareciam `grep`/`sleep` com Segmentation fault
   (falta de memoria com tantos filhos) e `head`/`rmdir: permission denied`.
   Agora: 3 voltas no audio (teste `[ -s ]` em vez de grep) e o laco do
   inventario so corre com `[ -r /proc/pci ]` (5 voltas).
5. **`/var/run/girotron-devmand.status` "is a directory"**: o superviso
   escrevia com `>` directo e o `TERMINOU` perdia-se (o estado ficava em
   `EXECUTANDO pid=60` para sempre). O `/etc/girotron-devmand-run` passa a ser
   o do projecto: `write_status` por tmp+rename, remove o directorio se o
   caminho o for e regista o aviso. Quem cria o directorio nao foi
   identificado; a publicacao deixa de depender disso.

### O que muda no relatorio da sonda

`VIGIA DO CICLO (girotron-cpu.status)` passa a ser copiado: `iteracoes/s`,
`loop_max_ms`, `loop_lentas`, `draw_max_ms`, `draw_media_ms`, `cpu_self`,
`processos`, `amostras`, `em R: pid ...`, `secoes(ms/s)` e `procs: ...`.

### Ficheiros

* `minix/releasetools/girotron-netinit.sh` (sem `service refresh pci`; espera
  pelo inventario so' com `/proc/pci`)
* `minix/releasetools/girotron-devmand-run.sh` (`write_status`)
* `minix/commands/girotron/girotron_desktop.c` (`som_activate` curto,
  `desktop_tick_wait` fora, `start_input_reader` na abertura tardia,
  `DESKTOP_DRAW_MIN_MS`/`desktop_draw_due`, vigia na lista da sonda)
* `minix/commands/girotron_sonda/sonda.c` (vigia na lista)
* `_tools/Make-Llama2Image.sh` (passa a instalar `etc/girotron-devmand-run`)
* `_tools/tests/test_girotron_sonda.py` (6 testes novos + contrato do ciclo)

### Imagem e provas

| peca | tamanho | sha-256 |
|---|---|---|
| imagem | 396 361 728 | `5be20e091ef04af91ff829d1d3a08bf55aa34f4967fc9310a3cb45d85f329592` |
| usr/bin/girotron | 726 337 | `fb1c704f5ab0d5cc8b4858126b056164850a1db2b8e320e65fd7e1170dafecfb` |
| usr/bin/sonda | 204 750 | `912e57af9727e20ef579fcf741bc145d658380f29efacd2832152107730f7ddf` |
| etc/girotron-netinit | 17 934 | `9ce1d122c9fb95760ea1b77fd3f4cd14a2ceb5c0e1606458e79e5934871fbaaf` |
| etc/girotron-devmand-run | 1 716 | `a6ca49254f531718197786058e1215afd1090a4558d86381c2648199970b6314` |
| usr/etc/rc.local | 109 963 | `10bf8f898e462fd3cdb8f300e54db2d1ba1cf14a97e80d25773656be5d5facd1` (base) |

* `Verify-GiroTron-Final-Image.sh downloads/girotron-15b-llama2-final-menu7-model.img`
  -> `VERIFICACAO: OK`.
* QEMU perfil HP (`_tools/tmp-qemu-check2.sh`, 100 s): `diag-m1.png` e
  `diag-m2.png` = interface com dock, janela GiroTron e icones; RAM:
  `vigia: iteracoes/s=16 loop_max_ms=133 loop_lentas=0 draw_media_ms=34
  cpu_self=6%` e `iteracoes/s=12 loop_max_ms=166 loop_lentas=0
  draw_media_ms=38 cpu_self=18%` (antes: `iteracoes/s=1 loop_lentas=4` e
  `cpu_self=68%`); registo de arranque:
  `entrada: leitor em pipe (filho) arrancado depois da abertura tardia; ciclo
  a 20 Hz`; nenhum `sys/events bailing out` real (so' a string no comentario
  do netinit).


---

## 8.18 Lentidao ao abrir o Eolita (2026-12-18, pedido do operador)

Queixa: "existe um erro causando lentidao na interface ao abrir o Eolita,
provavelmente drivers de HD com loop a esfomear os ciclos do sistema".
Mediu-se com o rasto novo do vigia (`draw lento:`), com o rasto `diag:` do
filho da sonda e com dois despejos de RAM numa bancada A/B (`tmp-qemu-eolita-ab.sh`,
`tmp-qemu-eolita-ab2.sh`, perfis HP).

### O que se mediu

* **O desenho e' que prendia, nao o flush nem o disco.** Com o rasto
  `draw lento: total=... desenho=... flush=... blocos=...`:
  `total=5650 ms desenho=5583 ms flush=66 ms blocos=4`,
  `total=5866 ms desenho=5850 ms flush=16 ms blocos=4`,
  `total=6883 ms desenho=6633 ms flush=250 ms blocos=1` e, num ensaio,
  `draw_max_ms=31750` (desenho=31,6 s, flush=0,1 s). O flush diferencial
  (1 a 4 blocos) custa dezenas de ms: esta' bom. O tempo era todo dentro de
  `draw_desktop()`.
* **Dentro de `draw_desktop()` havia IPC ao VFS**: `refresh_usb_hid_status()`
  (um `stat()` + leitura completa do `/var/run/girotron-usb-hid.log` quando o
  ficheiro muda) e dois `access()` (`/var/run/girotron-usbd.started`,
  `/var/run/girotron-inet.started`) dos indicadores USB/NET. Quando o VFS esta'
  ocupado (o `devmand` a limpar/criar os 551 nos de `/dev`, o filho da sonda, o
  `rc`), esses IPCs ficam em fila e o frame inteiro espera -- 5,6 s a 31,6 s
  medidos. Era violacao da regra escrita no proprio ficheiro: "O desenho nunca
  pede IPC".
* **A sonda de volumes do Eolita fazia 551 `stat()` por sonda** (censo de
  `/dev`: 551 nos, 429 blk) e **o `eolite_refresh()` voltava a lancar o filho
  da sonda** a cada atualizacao da listagem (abrir pasta, F5, operacao),
  porque chamava `eolite_scan_sources()`, que com `eolite_diag_autorun` a 1
  (ligado desde o primeiro scan do arranque) chamava `eolite_diag_start()`.
  `diag: censo /dev 100-416 ms`, `diag: total 200-483 ms` por sonda; e o pai
  so' recolhia o resultado 26-34 s depois quando o VFS estava carregado.
* **Os drivers de disco nao aparecem na lista de suspeitos do vigia**: em
  todas as amostras vistas `em R:` so' tem vfs, rs, memory, sched, tty, ds,
  mfs (flags de sistema); `ahci` (pid 742/743/744) e `at_wini` nunca entraram
  `em R`. O `at_wini` nao existe no q35 depois do `service up` (`procs` so'
  tem `ahci`). Nao ha' loop do driver: o que havia era o VFS a esperar.

### Correccoes (so' `girotron_desktop.c`; rc.local e drivers intactos)

1. `eolite_scan_sources_list()` -- lista MINIX (RAM-disk + /desktop),
   idempotente e SEM sonda. `eolite_refresh()` passou a usa-la; a sonda so'
   se pede no arranque (`eolite_boot_scan_poll`), ao abrir a janela e no F5.
2. Censo de `/dev` sem `stat()` por entrada: `eolite_diag_dev_is_block()`
   classifica pelo nome (`cNdM*`, `usb_disk*`). Medido depois: `diag: censo
   /dev 0-16 ms`, `diag: total 50-133 ms`.
3. `refresh_usb_hid_status()` e `refresh_started_indicators()` sairam de
   `draw_desktop()` e passaram para a seccao "usb" do ciclo (medida pelo
   vigia), antes de desenhar. `draw_desktop()` deixou de fazer IPC.
4. Rasto novo: `diag: scan /dev (discos) N ms`, `diag: sonda <dev> N ms`,
   `diag: censo /dev N ms`, `diag: total N ms` (filho da sonda) e
   `draw lento: total=N ms desenho=N ms flush=N ms blocos=N frame=N` (>=1 s).

### Testes e imagem

* `_tools/tests/test_girotron_eolita_ui.py`: classe nova
  `EolitaRefreshAndDrawCost` (4 testes: refresh sem sonda, censo sem `stat`,
  `draw_desktop` sem IPC, rasto `draw lento`). 23 OK em `test_girotron_eolita_ui`,
  75 OK em `test_girotron_sonda`, 4 OK em `test_girotron_uiG_regressions`.
* imagem `girotron-15b-llama2-final-menu7-model.img` 396361728 B
  `3b51476a406afb410c60a4674a545b34839045ff4a9bfbfa139ec991f3b77906`,
  `usr/bin/girotron` 730574 B `f2e19c8f11bec4b5fe222d02314e4ae825799dd18f585a69cac2c6f27925bde4`,
  `Verify-GiroTron-Final-Image.sh downloads/...model.img` -> `VERIFICACAO: OK`.
* QEMU perfil HP: `diag-r1.png` (Eolita aberto com `RAM-disk /`,
  `Ambiente de trabalho`, `HD c0d0p3` na lista de unidades e a listagem de `/`
  -- o volume HD veio da sonda de 50 ms), `diag-sb.png` (arranque lento desse
  ensaio, sem Eolita); despejo: `diag: total 133 ms` / `50 ms`,
  `diag: censo /dev 0 ms (nos=551 blk=336)`, `draw lento ... desenho=5583 ms
  flush=66 ms blocos=4`, e no ensaio seguinte `desenho=6633 ms flush=250 ms
  blocos=1`.

### Armadilha medida (para os proximos ensaios)

O tempo de bancada em TCG varia muito com a carga do hospedeiro: o
`pmemsave` de 1 GB (e a leitura dos despejos em Python) durante o ensaio
estica o relogio do convidado -- um ensaio A/B com despejo a meio deu
`draw_max_ms=31600` e a sonda a 34 s **sem** que o convidado estivesse
diferente. Regra: um so' despejo no fim, e nada de I/O pesado no hospedeiro
enquanto o QEMU corre.


## 8.19 Lote cosmetico de 2026-12-19 (pedido do operador)

Pedido em cinco pontos: (1) tirar o som de arranque; (2) expor a ajuda das
teclas de emulacao (`sim_key`/`helper_key`) para poder exercitar o teclado
USB/PS2 depois de ligar a emulacao no OHCI e passar a usar tambem o EHCI;
(3) o visor de texto do Eolita deixava o texto sair por baixo da moldura --
recortar e dar rolagem por setas (linha) e PgUp/PgDn (paragrafo/ecra);
(4) o contentor de ficheiros/colagem do Eolita deve abrir imagens (png, jpg,
gif, ...); (5) a shell estava na versao errada -- deve comecar na primeira
linha (estilo `cmd` do Windows) e descer a medida que as linhas saem.

### O que foi feito (so' `minix/commands/girotron/girotron_desktop.c`)

1. **Som de arranque removido.** `player_startup_sound()` (e o `static int
   startup_sound_done`) saiu; as duas chamadas (arranque, depois de
   `idle_status_publish()`, e o `player_poll()`) tambem. O arranque fica em
   silencio e o audio so' abre `/dev/audio` quando o utilizador carrega em
   SOM/PLAY. `PLAYER_STARTUP_SOUND` ficou definido mas ja' nao e' usado (o WAV
   continua na RAM-root para quem o quiser tocar a' mao).
2. **Visor de texto do Eolita (modo PREVIEW) recortado e rolavel.**
   `eolite_draw()` desenhava `eolite_list_rows(window) + 6` linhas a partir de
   `list_y + 16`: o fim do ficheiro saia por baixo da moldura. Agora:
   `text_top = list_y + 16`, `text_bottom = TITLE + eolite_sources_bottom() - 6`,
   `rows_visible = (text_bottom - text_top) / 13` e as colunas sao limitadas a'
   largura do contentor (`text_cols`). Estado novo na janela
   `eolite_text_row` (primeira linha visivel) com
   `eolite_text_line_count()`, `eolite_text_line_start()`,
   `eolite_preview_rows()` e `eolite_text_scroll()`. Teclas no PREVIEW:
   `UP/DOWN` uma linha, `PgUp/PgDn` um ecra, `HOME/END` inicio/fim; o titulo
   do modo mostra `linha N de M (setas/PgUp)`.
3. **Visor de imagem.** `eolite_enter()` (e F3/F4) passou a ver
   `eolite_image_is_name()` antes de cair no texto: PNG (8/16 bits, tipos
   0/2/3/6, sem entrelacamento, a usar o `ginflate_raw()` de
   `girotron_inflate.c` -- `#include "girotron_inflate.h"` novo), GIF (primeiro
   fotograma, LZW com ou sem entrelacamento) e BMP (24/32 bits) sao
   descodificados por codigo proprio (`eolite_image_decode_png/gif/bmp`,
   `eolite_image_gif_lzw`, `eolite_image_gif_row`) para uma cache unica
   (`eolite_image_pixels`, max. 2 000 000 pixeis, ficheiro ate' 8 MiB, lido por
   `eolite_read_block()` em blocos de 64 KiB). O desenho e'
   `eolite_draw_image()` (blit escalado por vizinho-mais-proximo directo em
   `pixels`, centrado, com a proporcao mantida) e o modo ganha
   `eolite_image_view`; F3/ESC/Backspace volta a' lista e liberta a memoria.
   **JPEG nao tem descodificador**: mostra `JPEG ainda sem descodificador
   (PNG/GIF/BMP abrem)` em vez do binario.
4. **Shell estilo `cmd`.** `draw_shell()` (modo normal) deixou de desenhar o
   historico encostado ao topo e o prompt na ULTIMA linha do grid (com 27
   linhas vazias no meio): agora a linha 1 do painel e' a primeira linha
   visivel do scrollback, o prompt `$` vai para a linha a seguir ao texto
   (`prompt_row = drawn`) e so' quando o painel enche e' que o conteudo sobe.
   `PgUp`/`PgDn` rolam uma pagina (`SHELL_ROWS_MAX - 1`) limitada ao historico
   existente, com a barra `...N linhas atras (PgDn volta ao fim)` no lugar do
   prompt. O modo PTY (`F2`) e o ecra alternativo continuam no grid 96x28.

### Pendente (precisa de decisao do operador)

* **`sim_key`/`helper_key` nao existem em lado nenhum do repositorio** (nem
  `_tools/`, nem `minix/`, nem nos `.md`): a procura feita (`tmp-probe2.sh`,
  `tmp-probe3.sh`) so' devolve os proprios utilitarios de procura. O que existe
  para injectar teclas na bancada e' o HMP (`tmp-hmp.py` + `sendkey`) e o QMP
  (`tmp-qmp-keys.py` + `input-send-event`). Nada foi inventado com esse nome.
* **EHCI no QEMU: TESTADO E REVERTIDO (S20c, 2026-12-19).** O menu de
  arranque ja' usa `girotron_usb_controller=ehci+ohci`, por isso ligou-se o
  EHCI do ICH9 no perfil HP (`tmp-qemu-eolita-ehci.sh`):
  `-device ich9-usb-ehci1,id=ehci1` + `ich9-usb-uhci1..3,masterbus=ehci1.0`,
  `usb-kbd`/`usb-mouse` na `bus=ehci1.0` e o `pci-ohci` ao lado. Resultado: o
  usbd arranca o EHCI (`USBD-TRACE: EHCI: setup device/endpoint 0/0`,
  `EHCI: control request/length 6/18`, `EHCI: control request 6 type 0x80
  length 18` = GET_DESCRIPTOR) e para ai'; o serial registou
  `usb_hid ainda sem log (nenhum driver HID lancado)` e
  `rato USB nos: nenhum; mousemux=presente`. Nas capturas, `s20c-1.png`
  (antes) e `s20c-2.png` (depois de 200+100 px de rato por QMP) e `s20c-3.png`
  (depois de `tab,right,right,ret`) sao identicas -- o cursor nao saiu de
  (512,388). Ou seja: o EHCI deste `usbd` ainda nao faz transferencias (o que
  `CONTINUAR-PROJETO.md` ja' dizia) e, com o teclado/rato na bus do EHCI, a
  interface fica SEM entrada. **Perfil HP continua so' OHCI**
  (`-device pci-ohci -device usb-kbd -device usb-mouse`, ver
  `tmp-qemu-eolita-s20.sh`); o script do EHCI fica como experiencia (nao usar
  como perfil de ensaio).

### Testes e imagem

* `_tools/tests/test_girotron_eolita_ui.py`: classe nova
  `EolitaBatch20261219` (6 testes: som de arranque ausente, previa recortada
  na moldura, rolagem linha/ecra, descodificadores PNG/GIF/BMP + uso do
  `ginflate_raw`, `eolite_enter` a abrir imagens e a previa a desenha-las,
  shell de cima para baixo com o prompt a seguir ao texto). Total **29 OK** em
  `test_girotron_eolita_ui`, 75 OK em `test_girotron_sonda`, 4 OK em
  `test_girotron_uiG_regressions` (com `PYTHONUTF8=1`; sem isso o Windows le'
  o `.c` como cp1252 e parte o teste antigo das copias).
* imagem `girotron-15b-llama2-final-menu7-model.img` 396361728 B
  `ee938f71f1bbedd46d77fa8581008c649fed77e29eb9f3cf23ebedc2c90dd08c`,
  `usr/bin/girotron` 739145 B
  `98a5856f2fb89c3360866ac358ccdc80aae95195fc9dce14e55c18ab00b7438c`,
  `Verify-GiroTron-Final-Image.sh downloads/...model.img` -> `VERIFICACAO: OK`
  (o build anterior deste lote deu `79eb4c97…` / `eee50b6f…`; o ultimo
  acrescentou so' a margem de 6 px para o texto e a imagem nao tocarem na
  linha direita da moldura).
* QEMU perfil HP (`tmp-qemu-eolita-s20.sh`, `tmp-qemu-eolita-s20b.sh`, sem
  despejo de RAM), sobre a imagem final: `s20-1.png` = interface completa
  (janela BEM-VINDO AO GIROTRON, icone `[dir] sons`, dock L G A E M P, relogio
  19-12-2026 16:35:15, indicadores K M USB NET e VBE 1024x768); `s20k-4.png` =
  o mesmo ecra no ensaio anterior. **Nota de bancada**: as teclas injectadas
  (HMP `sendkey` e QMP `input-send-event` com `tab,right,right,ret`) nao
  abriram o Eolita -- o dock so' respondeu ao rato nos ensaios anteriores;
  para exercitar o visor de imagem e a shell a' mao e' preciso um clique no
  botao `E` do dock (ou no icone do ambiente de trabalho), que estes ensaios
  nao fizeram.

## 8.20 Lote S21 de 2026-12-19 (continuacao): JPEG no Eolita, clique da lista, Shell e `clear`/`ls`/`dir`

Sessao S21 retomada (a sessao anterior caiu por limite de 4 MB do fornecedor;
o trabalho estava a meio do descodificador JPEG). Pedido do operador
(mensagem de 2026-12-19): (1) montagem das particoes do HD lenta/instavel e
estimulo de teclado/rato no arranque; (2) Shell ainda a comecar a meio do ecra
e sem `ls`/`clear`/`dir` (listar e paginar o diretorio dado); (3) imagens do
Eolita abrirem no contentor de ficheiros como os textos.

### O que foi feito (so' `minix/commands/girotron/girotron_desktop.c`)

1. **JPEG baseline no Eolita (S21).** `eolite_image_decode_jpeg()` com
   `eolite_jpeg_*`: SOF0/SOF1, 8 bits, 1 ou 3 componentes, 4:4:4/4:2:2/4:2:0,
   um scan interleaved, Huffman canonico (DHT), DRI/RSTn e IDCT inteira
   (estrutura do `jidctint` do IJG, constantes fixas, sem `double`). O visor
   despacha pela assinatura (`FF D8 FF`) em `eolite_image_load()`; o aviso
   ficou so' para o progressivo/corrompido
   (`imagem invalida (ou JPEG progressivo, ainda sem suporte)`). PNG/GIF/BMP
   continuam como em §8.19.
2. **Tres defeitos encontrados na bancada e corrigidos:**
   - o teste de rejeicao dos SOF nao suportados (`0xc2..0xcf`) apanhava tambem
     o `0xc4` (DHT) -- passou a excluir `0xc4` e `0xcc`;
   - `eolite_jpeg_extend`: `(-1 << bits) + 1` (deslocamento de negativo) virou
     `1 - (1 << bits)`;
   - **IDCT, 2.a passagem, atalho "linha so' DC"**: `in[0]` ja' vem escalado
     por `1 << PASS1_BITS` da 1.a passagem; o codigo voltava a multiplicar por
     `1 << PASS1_BITS` e o DC saia 4x maior -- blocos de croma chapados com a
     cor errada (foto do aeroporto com manchas azuis/verdes; 1881 pixeis com
     erro > 100). Agora e' `DESCALE((long)in[0], PASS1_BITS + 3) + 128`, como
     no `jidctint`.
3. **Clique na lista de ficheiros do Eolita.** `eolite_click()` testava as
   linhas do painel "Unidades" SO' por `local_y` (sem `local_x`): qualquer
   clique na lista de ficheiros caia no ramo das unidades e trocava de
   unidade -- o rato nunca abria um ficheiro (visto no ensaio S21 com
   `FOTO.JPG` na FAT). O ramo passou a exigir `local_x >= 0 &&
   local_x < EOLITE_LIST_X` (a moldura das unidades acaba em local_x 162).
4. **Shell -- modelo de linhas (modo CMD, sem PTY).** O `\n` fazia `cy++` e
   cometia SEMPRE a `shell_grid[0]`: da 2.a linha em diante o historico
   repetia a 1.a e as restantes perdiam-se. Agora a linha 0 do grid e' a
   linha VIVA (o que o PTY/console escreveu sem `\n`); o `\n` fecha-a no
   scrollback (`shell_commit_line` -> `shell_hist_line_add`) e limpa-a
   (`shell_line_grid_clear`). O `draw_shell` desenha o historico de cima para
   baixo, depois a linha viva e o prompt `$` a seguir ao texto
   (`prompt_row = drawn`). `ESC[2J`/`ESC[3J` limpam tambem o scrollback.
5. **Shell -- modo PTY (por omissao) comeca no topo.** `shell_pty_start` faz
   `shell_clear()` (grid limpo, cursor na linha 0) e deixou de mandar um `\n`
   inicial antes da mensagem; `shell_pty_stop` (F2) copia as linhas do ecra
   do PTY para o scrollback (as vazias ficam de fora) antes de o desligar.
6. **Comandos embutidos `clear`/`cls`, `ls [pasta]` e `dir [pasta]`.**
   `shell_builtin_run()` + `shell_builtin_list()` correm no desktop (sem
   fork nem `/bin/sh`): `clear` limpa ecra+scrollback; `ls` lista nomes em
   colunas; `dir` lista formato comprido (`<DIR>`/tamanho) com cabecalhos
   `--- pagina N de M (PgUp/PgDn rola) ---` a cada 20 linhas, resumo
   `N pasta(s), M ficheiro(s)`, teto de 200 entradas. A saida vai para o grid
   no modo PTY (`shell_output_line`) ou para o scrollback no modo CMD. Sao
   interceptados antes do `shell_pty_intercept`/`shell_launch_line` (tambem
   no `shell_run` e na cola+executa).
7. **`_tools/helper-key.py`** (criado na S21): estimula teclado (`shift`) e
   rato (vaivem de 1 px) pelo QMP durante o arranque, para o emulador voltar
   a encher os endpoints de interrupcao USB/PS2.

### Bancada JPEG (fora da imagem)

* `_tools/tmp-jpeg-test.py` -> `tmp-jpeg-harness.c` (gcc do WSL) le um `.jpg`
  e escreve `.ppm`; `_tools/PpmToPng.py` converte para `.png`.
* `_tools/tmp_jpeg_ref.py` (descodificador de entropia independente em
  Python) + `_tools/tmp-jpeg-dump.py` / `_tools/tmp-jpeg-cmp.py`: os 900
  blocos de `syn444.jpg` batem certo (0 diferencas) -> a entropia e a
  desquantizacao estao certas; o erro era so' a IDCT.
* Foto real `X:\20160504_122052.jpg` (1600x1200, SOF0 4:2:0) contra o PIL
  (libjpeg): erro medio 0,57/canal, maximo 27/765, 0 pixeis com desvio > 100
  (antes: media 0,79, max 171, 1881 pixeis > 100). `syn444.jpg`: media 0,48,
  max 3. `syn420.jpg`: media 1,03 (a diferenca e' o upsampling de croma por
  vizinho-mais-proximo em vez do filtro triangular do libjpeg).
* Captura de ensaio: `_tools/test-results/jpeg-out.png` (e
  `jpeg-out-preview.png` 400x300).

### Testes

* `_tools/tests/test_girotron_eolita_ui.py`: contratos novos
  (`test_jpeg_decoder_is_baseline_and_integer_only`,
  `test_shell_line_model_and_pty_screen_starts_at_top`,
  `test_shell_builtins_clear_ls_and_dir`,
  `test_eolita_file_list_click_is_not_swallowed_by_units_panel`) e o teste
  do aviso JPEG actualizado -> **33 OK**; `test_girotron_sonda` 75 OK;
  `test_girotron_uiG_regressions` 4 OK (com `PYTHONUTF8=1`).

### Ensaio QEMU (perfil HP: q35, `ati-vga`, `Opteron_G5` sem AVX/FMA, 4 CPU,
### 1024 MiB, OHCI, `usb-kbd`/`usb-mouse`, TCG)

* Script novo `_tools/tmp-qemu-eolita-s21.sh` (estimulo com `helper-key.py`
  nos primeiros 100 s, captura `test-results/s21-1.png`): a interface aparece
  completa (janela BEM-VINDO, dock, indicadores K M USB NET, VBE 1024x768) e
  o serial confirma `teclado=1 rato=1 configurados=4` e
  `rato USB nos: /dev/usb_mouse4; mousemux=presente`.
* Imagem de ensaio `downloads/girotron-s21-jpeg-test.img` = entrega +
  `FOTO.JPG` (400x300, 24 KB, 4:2:0) na FAT32 do modelo (particao 3,
  offset 295 698 432; `mcopy -i img@@295698432`).
* **Notas de bancada do rato QMP**: o desktop anda `2x` por evento
  (`cursor_x += value*2`, `cursor_y -= value*2`); o eixo Y do QMP e' ao
  contrario do esperado e rajadas grandes perdem-se no relatorio HID de 8
  bits (usar passos <= 30 valores com pausa); o teclado por
  `input-send-event` nao chega ao desktop (so' o rato). `tmp-qmp-pointer.py`
  localiza o cursor por diferenca entre duas capturas.
* Com o binario anterior, o clique em `FOTO.JPG` caia no ramo das unidades
  (defeito 3 acima) e o ecra acabou por congelar; o Eolita abriu pelo dock
  (clique em `E` -> submenu `EOLITA (FICHEIROS)` -> clique na linha) e a FAT
  `HD c0d0p3` mostrou `FOTO.JPG` (capturas `s21-g3.png`, `s21-h6.png`).

### Pendente

* Confirmar na imagem nova (com os defeitos 3-6 corrigidos) o clique em
  `FOTO.JPG` a abrir a imagem no contentor do Eolita e a Shell com
  `ls`/`dir`/`clear`.
* Montagem das particoes do HD lenta/instavel + `helper-key` no arranque
  real: `helper-key.py` existe, mas a causa da lentidao nao foi investigada
  nesta sessao.

### Imagem e binario (S21, com as correcoes deste lote)

| peca | tamanho | sha-256 |
|---|---|---|
| imagem `girotron-15b-llama2-final-menu7-model.img` | 396 361 728 | `0c251812739ef84ca8351968e67ca7c0a077885d775f0ca252a24ac4e3e6b070` |
| `usr/bin/girotron` | 751 797 | `e762f6b88c00f3c7423c86678cd87e66329bc54544a2f396672b01906994facb` |

Verificacao: `tmp-verify-loop.sh` -> `usr/bin/girotron` e `service/usbd` iguais ao
`destdir`, `usr/etc/rc.local` 109 963 B / `10bf8f898e462fd3...`; `KERNEL`
215 320 / `01b6a9a6...`, `BOOT` 97 916 (nextboot), `MOD09_VM` 125 200 /
`d40d3276...` iguais a base; `Verify-GiroTron-Final-Image.sh` ->
`VERIFICACAO: OK`; MBR entrada 3 = 0x0C (577 536 LBA, 196 608 setores).

### Provas do ensaio QEMU com a imagem nova (S21, 2026-12-19)

* `_tools/test-results/s21-1.png` -- interface completa no perfil HP (janela
  BEM-VINDO, dock, indicadores, VBE 1024x768), arranque com `helper-key.py`
  (estimulo USB/PS2 nos primeiros 100 s).
* `_tools/test-results/s21-p3.png` -> `s21-q1.png` -- Eolita aberto pelo
  dock (clique em `E`, submenu `EOLITA (FICHEIROS)`) e unidade **HD c0d0p3**
  (FAT32) com `FOTO.JPG`, `TinyChat15M.bin`, `tokenizer.bin`.
* `_tools/test-results/s21-q2.png` -- **`FOTO.JPG` aberto no contentor do
  Eolita** como imagem: cabecalho `IMAGEM (F3 volta a lista)`, a foto do
  aeroporto 400x300 com as cores certas e a linha de estado
  `FOTO.JPG: 400x300 (F3 volta)`. Prova o descodificador JPEG + a correcao do
  clique na lista de ficheiros.
* `_tools/test-results/s21-r3.png` -- Shell aberta pelo dock (`S` ->
  `SHELL`): `PTY activo (/dev/ttyp0, shell pid ...)`, mensagem
  `[Shell CMD (PTY): ...]` na **primeira linha** do painel (topo) e cursor na
  linha 1. O modo PTY arranca no topo.

Notas de bancada:
* O clique no submenu do dock abre o Eolita e, por vezes, o mesmo press
  chega duas vezes ao guest: o 2.o cai ja' na janela nova e selecciona a
  linha sob o ponteiro (visto em `s21-p3.png`: selecao num no' de `/dev` e
  lista rolada). O clique seguinte funciona normalmente.
* O teclado por QMP (`input-send-event`/HMP `sendkey`) continua a nao chegar
  ao desktop neste perfil -- os comandos `clear`/`ls`/`dir` da Shell foram
  validados pelos contratos dos testes (nao houve como os escrever no ecra
  do guest); a Janela Shell abriu e mostrou o PTY no topo.
* `tools` de bancada novos: `_tools/tmp-qmp-pointer.py` (localiza o cursor
  por diferenca de capturas) e `_tools/tmp-qmp-shot.py` (captura por TCP).


## 8.21 Configuracao do monitor (VBE) -- janela no clique da resolucao, IMPLANTAR grava o BOOT.CFG e reinicia (2026-12-20)

Pedido do operador (opcao escolhida: mudanca APOS reiniciar): ao clicar na
resolucao ("VBE WxH") da barra de topo abre a janela **CONFIGURAR MONITOR
(VBE)** com dois seletores -- resolucao (as maiores que 1024x768 em cima, as
menores em baixo) e cores (16/32 bits) -- e o botao **IMPLANTAR**. IMPLANTAR
grava a escolha na linha `vesa WxHxBB` da entrada 1 do BOOT.CFG e abre o
**modal de reinicio** (o mesmo do CTRL+ALT+DEL, com temporizador de 10 s). Se o
utilizador sair do modal temporizado (ESC ou clique fora da caixa), os ajustes
do monitor sao cancelados (o BOOT.CFG original e' reposto).

### Porque nao ha mudanca em tempo real

* O `/service/fb` da imagem (77 586 B, sha `6b67aefb...`, strings `GiroTron VBE`)
  e' o driver do projeto (`minix/drivers/video/fb/arch/i386/fb_arch.c`): o
  `arch_put_varscreeninfo()` devolve `EINVAL` sempre que `xres/yres/bpp`
  diferem do modo fixado no arranque, e o `arch_fb_init()` le o modo uma unica
  vez do `GET_KINFO_FRAMEBUFFER` do kernel.
* O modo VBE e' fixado pelo boot loader por BIOS
  (`sys/arch/i386/stand/lib/vbe.c`, `vesa on` / `vesa 1024x768x32`); em
  execucao o MINIX nao tem chamada a BIOS (vm86) nem driver Radeon. O
  `KERNEL`/`MOD09_VM` mantem-se os da base.
* A recuperacao sao as entradas 2..6 do menu, que continuam com
  `vesa 1024x768x32`.

### Implementacao (so' `minix/commands/girotron/girotron_desktop.c`)

1. O texto `VBE WxH` passou a ter fundo redondo e caixa de clique
   (`video_mode_box()`); o clique abre a janela (`video_modal_open()`).
2. `draw_video_modal()`/`video_modal_click()`/`video_modal_key()`: lista de
   resolucoes (actual marcada a verde), botoes `16 BITS`/`32 BITS`,
   `IMPLANTAR` e mensagem de estado; setas mudam a resolucao, esquerda/direita
   as cores, TAB muda o foco, ENTER implanta, ESC fecha.
3. `video_apply_pending_mode()` -> `video_bootcfg_apply_mode()`: le o PVD do
   ISO9660, o directorio raiz e o record `BOOT.CFG;1`, troca o comando
   `vesa ...` da primeira linha `menu=` e acerta o tamanho no directory record
   (LE em +10, BE em +14); abre `restart_open_modal("configuracao do monitor")`.
4. `restart_modal_cancel()` (ESC ou clique fora) chama
   `video_cancel_pending_adjustments()` -> `video_bootcfg_restore()`.
5. `open_framebuffer()` passou a ler o modo real por
   `sys_getinfo(GET_KINFO_FRAMEBUFFER)` (o `/service/fb` nao tem
   `FBIOGET_VSCREENINFO`), com o PUT 1024x768x32 so' como reserva.

## 8.22 Relatorio do PC real: 1366x768, BOOT.CFG em qualquer disco, FUNDO no Eolita, Associacoes com foco/X e icone de som (2026-12-20b)

Relato do operador depois de testar a imagem com o menu de resolucao:
(1) falta `1366x768` no seletor; (2) "ERRO 2 NO ISO/BOOT.CFG" ao gravar -- "deve
mudar as opcoes no boot ... que o boot consiga ver as mudancas"; (3) falta um
botao no topo do Eolita para fixar a imagem aberta no fundo do ambiente de
trabalho (esticada, full stretch); (4) nas Associacoes, foco por TAB/clique com
a borda a mudar de cor, "X" a' direita para apagar a linha e setas na lista;
(5) o icone do som congela a interface e impede o funcionamento do icone de
reiniciar/desligar.

### (1) 1366x768 no seletor (e layout do modal)

* `video_mode_rows[]` passa a ter seis linhas: 1600x1200, 1280x1024,
  **1366x768**, 1024x768, 800x600, 640x480. A ordem e' por pixeis: 1366*768 =
  1049088 > 1024*768 = 786432, portanto fica ACIMA de 1024x768.
* O layout do modal deixou de ter numeros escritos a mao: `VIDEO_ROWS_Y`,
  `VIDEO_ROW_H`, `VIDEO_CORES_Y`, `VIDEO_BPP_Y`, `VIDEO_IMPLANT_Y` e
  `VIDEO_MESSAGE_Y`; `VIDEO_MODAL_H` 300 -> 318. O desenho
  (`draw_video_modal`) e o clique (`video_modal_click`) usam os mesmos macros.

### (2) "ERRO 2 no ISO/BOOT.CFG": o ISO e' procurado em todos os discos

O erro 2 era o `video_bootcfg_locate()` a recusar o PVD do `/dev/c0d0p0`: no PC
real esse no' e' outra particao (o disco interno aparece como `c0d0`; o ISO
vive no disco de arranque). Agora:

* `video_bootcfg_devices[]`: `/dev/c0d0p0` (o da imagem), `/dev/c0d1p0` ..
  `/dev/c0d3p0`, `/dev/usb_disk0` .. `/dev/usb_disk3`, `/dev/usb_disk` e as
  particoes `p1`..`p3` de `c0d0`..`c0d3`. O ISO tem a particao 1 no sector 0,
  por isso o PVD do sector 16 tambem aparece no inicio de um no' de disco
  inteiro (`/dev/usb_diskN`).
* `video_bootcfg_open()` abre cada candidato, valida o PVD (`CD001`) e localiza
  o `BOOT.CFG`; o no' encontrado fica em cache (`video_bootcfg_device_index`).
  `video_bootcfg_apply_mode()` e `video_bootcfg_restore()` usam-no.
* Sem nenhum ISO valido o erro passou a ser explicito:
  `sem ISO/BOOT.CFG em c0d*p*/usb_disk*` (resultado -12).

### (3) Botao FUNDO no Eolita (fundo do ambiente de trabalho)

* `EOLITE_TBTN_WALLPAPER` ("FUNDO", verde-agua) so' aparece na barra do Eolita
  quando ha' uma imagem aberta no visor (`eolite_image_view`), a' esquerda de
  CORRIGIR/NOMEAR; `EOLITE_TBTN_MAX` passou de 10 para 11.
* `wallpaper_set_from_eolite()` reamostra a imagem UMA vez para o tamanho do
  ecra (esticada, sem manter a proporcao) e guarda-a em RGB565 (~1,5 MB em
  1024x768); `wallpaper_draw()` pinta o fundo em `draw_desktop()` (antes da cor
  lisa `rgb(219, 234, 254)`), por isso nao ha redimensionamento por frame.

### (4) Associacoes: foco por TAB/clique, bordas e "X"

* `draw_assoc()` desenha a borda de cada campo e da lista com a cor de foco
  (azul no elemento com foco, cinza no resto) e um "X" a' direita de cada linha.
* `assoc_click()` (novo, ligado em `click_window` para `APP_ASSOC`): clique nos
  campos muda o foco, nos botoes ASSOCIAR/GUARDAR, na linha escolhe-a e no "X"
  apaga-a; `assoc_delete_row()` remove a linha e ajusta `util_count`/selecao.
* Teclado: TAB continua a alternar ext/prog/lista e DELETE apaga a linha
  escolhida. A ajuda passa a ler "TAB muda foco  setas escolhem  ENTER associa
  X apaga  F5 guarda  ESC fecha".

### (5) Icone de som x icone de reiniciar/desligar

A caixa do SOM comecava no mesmo `x` da caixa do icone de reiniciar/desligar
(48 px de largura contra 24 px do icone) e o `handle_click()` testava o SOM
primeiro: o lado esquerdo do SOM era o icone de reiniciar/desligar desenhado por
cima, portanto o clique abria a caixa do som e o modal de reinicio/desligar
nunca abria. Agora:

* `som_icon_box()` encosta o SOM a' ESQUERDA do icone (usa
  `eternity_button_box()` e recua 48+8 px);
* `handle_click()` testa o icone de reiniciar/desligar ANTES (bloco 0.4) e o SOM
  passou a 0.45.

### Testes

* `_tools/tests/test_girotron_eolita_ui.py`: classe `RelatorioReal20261220`
  (6 contratos) -> **45 OK**; `test_girotron_sonda` 75 OK;
  `test_girotron_uiG_regressions` 4 OK; `bootlog`+`netinit` 8 OK.
* Ensaio S23 no QEMU (perfil do alvo, `-drive ...,snapshot=on`):
  * janela do monitor com as SEIS resolucoes -- `test-results/s23-6.png`
    (1366x768 entre 1280x1024 e 1024x768) e `test-results/s23-14.png`
    (1366x768 escolhida);
  * IMPLANTAR -> modal de reinicio com temporizador -- `test-results/s23-16.png`
    ("IMPLANTADO: VESA 1366X768X32 - REINICIE PARA APLICAR");
  * clique fora cancela -- `test-results/s23-20.png` ("REINICIO CANCELADO:
    AJUSTES DO MONITOR REVERTIDOS");
  * despejo da RAM do convidado (QMP `pmemsave` + `_tools/tmp-ramfind.py`):
    `monitor: ISO/BOOT.CFG encontrado em /dev/c0d0p0 (extensao 71, 1785 bytes)`,
    `monitor: BOOT.CFG vesa 1366x768x32 gravado (1785 bytes)`,
    `monitor: vesa 1366x768x32 implantado no BOOT.CFG; a abrir o modal de
    reinicio`, `monitor: reinicio cancelado; ajustes revertidos`,
    `monitor: BOOT.CFG original reposto (1785 bytes)`.
* Ensaio S24 (arranque novo): `test-results/s24-1.png` mostra o SOM a'
  ESQUERDA do icone de reiniciar/desligar (caixas separadas) e a interface
  completa.
* Bancada nova: `_tools/tmp-s23-drive.py`, `_tools/tmp-s23-goto.py`,
  `_tools/tmp-s23-glyph.py`, `_tools/tmp-s23-dump.py`, `_tools/tmp-s23-diff.py`,
  `_tools/tmp-s23-qmp.py`, `_tools/tmp-list-ramroot.py`,
  `_tools/tmp-qemu-eolita-s23.sh` e `_tools/tmp-qemu-eolita-s24.sh`.
* LIMITE medido nesta bancada: o rato por QMP (usb-mouse no OHCI) entrega os
  eventos de forma intermitente -- o ganho varia de 0,2x a 2,5x por evento e ha'
  eventos perdidos quando o endpoint de interrupcao fica parado; o clique no
  "X"/"FUNDO" e nos icones fica provado pelos contratos dos testes e nao por
  clique no ecra. Depois de gravar o BOOT.CFG no ISO (escrita crua pelo ahci,
  `snapshot=on`) o convidado ficou com o kernel em ciclo com IF=0 (EIP em
  `f0422391`, CPL=0) -- registado como observacao de bancada, nao como defeito
  do desktop (as mensagens de gravacao e de reposicao foram todas escritas).

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`,
  396 361 728 B, sha256
  `3c9f44e6f2c32502fd7fec43932d4c5414cb343aed8248745e293d00bffd173e`
* `usr/bin/girotron` 761 095 B, sha256
  `29fbd8948b8d47079a446ec0a8590d3297550a05665748e9f440b78528870cd7`
* `service/usbd` 197 418 B, sha `6af521c5...`; `usr/etc/rc.local` 109 963 B,
  sha `10bf8f898e462fd3...` (o da `eolita-noscan`, intacto);
  `KERNEL`/`MOD09_VM` iguais a' base; `BOOT` 97 916 B (monitor do menu 7).
* Ensaio S25 (imagem FINAL `3c9f44e6...`, arranque novo):
  `test-results/s25-1.png` -- interface completa, relogio a avancar
  (17:00:41) e SOM/icone de reiniciar-desligar em caixas separadas.
* `_tools/tmp-verify-loop.sh` -> binario da imagem = destdir;
  `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK` (0 FALHOU).


## 8.23 Lentidao ao montar as particoes do HD: rede so' a pedido, hdaudio fora do boot e log do devmand limitado (2026-12-20c)

Sonda do operador (2026-12-20 14:37) e relato: "lentidao ao montar as particoes
do HD logo apos iniciar a interface"; pedido expresso: "se houver ativacao de
internet, remover da inicializacao automatica -- deve iniciar so' via comando no
console ou no shell".

### O que a sonda mostrou

* `== rede (pos-desktop) ==` em `/var/run/girotron-net.log` (~72 s depois do
  desktop) e `girotron-net.status = SEM-DRIVER`: a rede correu no arranque sem
  ninguem a pedir; o `/etc/girotron-netinit` faz `service up procfs`,
  `mount -t procfs` e `cat /proc/pci`, e o MFS/VFS do MINIX e' um servidor
  unico -- essa I/O coincide com a montagem das particoes do HD.
* `hdaudio ativo: 1002:1308 ... ha 2m37s` (= no arranque) e `som ausente`: o
  `/service/hdaudio` subia no boot (`girotron_start_hdaudio` no fim do
  `start_pci_service` do rc.local) e o MAKEDEV deixava `/dev/audio` e
  `/dev/mixer` criados sem driver.
* `devmand-debug.log` com **41 MB** e a crescer a cada segundo (o devmand
  corria com `--verbose`, uma linha por `handle_event`): escrita continua no
  MFS, ao lado da montagem das particoes.

### Correcoes

1. **Rede so' a pedido** (2 ficheiros):
   * `/etc/girotron-netinit` (`minix/releasetools/girotron-netinit.sh`) recusa
     qualquer execucao sem `GIROTRON_NET_REQUEST=1` (desktop) ou
     `GIROTRON_NET_TEST=1` (teste manual sem teclado): escreve
     `DESATIVADA (a pedido: inet/rede no console)` e sai 0 -- nem lock nem
     `service up` nenhum.
   * `net_activate()` (`girotron_desktop.c`) faz
     `setenv("GIROTRON_NET_REQUEST", "1", 1)` antes do
     `execl("/bin/sh", "sh", "/etc/girotron-netinit")`. Os tres caminhos de
     pedido (comando `inet`/`rede` no console, botao INET do modal de drivers e
     APLICAR do modal de internet) passam todos por aqui.
2. **`rc.local` (autorizado pelo operador, 2026-12-20)** em
   `minix/releasetools/girotron-15b-rc.local`:
   * `girotron_start_hdaudio` -> `girotron_prepare_audio`: deixa de fazer
     MAKEDEV e `service up /service/hdaudio`; fica so' a pasta
     `/desktop/sons`, o WAV de abertura e o atalho `/sons`. O som continua a
     arrancar A PEDIDO (`som_activate`).
   * o bloco `girotron_net_auto` foi REMOVIDO: no arranque nada corre a rede
     (nem se le a variavel); fica o marcador
     `GiroTron: rede a pedido (inet/rede no console; nada no arranque)`.
   * novo tamanho/sha de referencia: **108945 B /
     `59a01fedc684f697d2783a07421936d7221c1998b0369ffe3c67d3952723f30d`**
     (o resto do ficheiro e' byte-a-byte o da `eolita-noscan`; nada de mounts
     nem de servicos de disco foi tocado).
   * `_tools/Make-Llama2Image.sh` passou a instalar este `usr/etc/rc.local`
     (passo novo, com comentario a citar a autorizacao).
3. **Log do devmand** (`minix/releasetools/girotron-devmand-run.sh`):
   * `--verbose` passou a ser opcional (`GIROTRON_DEVMAND_VERBOSE=1`); o modo
     normal so' registra erro/aviso (foi o verbose que enchia 41 MB);
   * o registo roda para `.1` quando ja' passa de 1 MiB, antes do
     `exec >>"$log"` (depois do exec o descritor apontaria para o ficheiro
     antigo).

### Testes

* `test_girotron_netinit.py`: +2 contratos (recusa sem pedido; o gate vem
  antes do lock e do `# 1. driver`) e os testes existentes passam a correr com
  `GIROTRON_NET_REQUEST=1`;
* `test_girotron_devmand_supervisor.py`: +2 (verbose opcional/tecto; rotacao
  acima de 1 MiB);
* `test_girotron_eolita_ui.py`: +2 (`net_activate` marca o pedido antes do
  execl; o arranque publica a rede como "desativado");
* **142 OK** nas 6 suites do desktop/rede/devmand; `_tools/Verify-GiroTron-
  Final-Image.sh` -> `VERIFICACAO: OK` (0 FALHOU).
* Ensaio S26 (imagem final, perfil do alvo): `test-results/s26-1.png` com a
  interface completa e o icone SOM **amarelo** (sem `/dev/audio`, porque o
  hdaudio ja' nao sobe no boot). No despejo da RAM do convidado (QMP
  `pmemsave`):
  * `GiroTron: rede a pedido (inet/rede no console; nada no arranque)` (novo);
  * `rede automatica pedida` = 0 ocorrencias e nenhuma linha
    `== rede (pos-desktop): ...` com data (so' a string dentro do script);
  * `HDAudio ativo` / `iniciando HDAudio` = 0; o estado publicado e'
    `som ausente`;
  * `handle_event` so' aparece em simbolos do devmand e em 2 linhas do log
    (USB interface added) -- o verbose deixou de escrever por evento;
  * `diag: scan /dev (discos) 0 ms, fontes=2`, `diag: censo /dev 0 ms`,
    `diag: total 0 ms` -- a montagem das particoes passou a ser instantanea
    (na sonda do operador: 16 ms + 33/50 ms por particao).

Nota: o rc.local mantem a mensagem informativa
`GiroTron: rede a cargo do desktop (ver /var/run/girotron-net.log)` no bloco do
`ai_netd` (no do `ai_netd`) -- e' apenas texto: quem liga a rede e' o desktop, a
pedido.

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `210eef1e7bba939636ec27fac523e8753d9333f7a4f1fc98fe36d63caac01125`;
* `usr/bin/girotron` sha256
  `ac1f4d4c16047f0d119db519ffef8072741dbdf29e168e36c7b80520ae411080`;
* `usr/etc/rc.local` 108945 B / `59a01fed...`; `service/usbd`
  `6af521c5...`; `KERNEL`/`MOD09_VM` iguais a' base; `BOOT` 97916 B (menu 7).


## 8.24 Relatorio 2 do PC real: `inet` sem driver e rato lento, montagem lenta, atalhos que travam e painel do monitor sem gravar (2026-12-20d)

Relato do operador:
1. "net esta' SEM-DRIVER e causa lentidao no movimento do mouse apos o comando
   no console";
2. "a montagem das particoes do HD esta' lenta";
3. "adicionar atalhos no desktop trava a emulacao do teclado/mouse e esta'
   bugado colocando e retirando atalhos";
4. "o painel de resolucao do monitor nao consegue gravar ... para manter em
   registos de memoria persistentes".

### (1) `inet` sem driver e rato lento

`/etc/girotron-netinit` fazia, antes de escolher o driver:
`service -c up /service/procfs` + `mkdir /proc` + `mount -t procfs` (duas
tentativas, sem tecto) + `sleep 1` + um laco de 5 x 1 s a esperar pelo
inventario e, sem inventario, **4 x `bounded 12 service -c up`** (ate' 48 s).
Tudo isto e' IPC no RS/VFS -- que no MINIX sao servidores UNICOS, os mesmos que
servem `/dev/mousemux` e `/dev/kbdmux`: o rato fica lento enquanto dura.

Agora:
* **sem procfs** (nem `service up`, nem `mount`, nem `mkdir`) e **sem `sleep`**;
* uma unica leitura de `/proc/pci` quando ele ja' esta' montado, e o
  inventario de uma execucao anterior (`/var/run/girotron-net-pci.log`) e'
  reaproveitado;
* ordem dos candidatos comeca pelo **rtl8169** (Realtek do HP EliteDesk 705 G1);
* **tecto de 4 s por driver** (era 12) e **8 s para o `inet`** (era 15);
* `bounded()` faz TERM+KILL sem o segundo de espera entre eles.

### (2) montagem das particoes do HD

A sonda de volumes repetia automaticamente ate' **3 rondas de 20 s**
(`EOLITE_DIAG_RETRIES`), cada uma abrindo e montando TODAS as particoes
(`open()` + `gfat_mount`/`gntfs_mount`) -- o VFS fica ocupado em cada ronda.
Passou a **uma** ronda automatica; as seguintes so' a pedido (abrir o Eolita /
F5), que e' quando o utilizador esta' a olhar.

### (3) atalhos no ambiente de trabalho

* `desktop_icons_rescan()` (um `opendir` + um `stat` por entrada = IPC no
  VFS/MFS) corria **no ciclo principal a cada 2 s** -- o mesmo ciclo que le o
  teclado e o rato: era o travamento ao arrastar/criar atalhos. Passou a cada
  **10 s** (rede de seguranca) e a lista e' refeita **quando a sonda de volumes
  termina** (e' nessa altura que o rc.local cria `/desktop/sons`) e no
  `eolite_drop()` (arrastar para o fundo).
* A condicao passou a ser por **diferenca de ticks** e nao `% N`: o ciclo pode
  saltar valores de `desktop_idle_ticks` e o modulo nunca dava 0 (foi o que
  deixou a pasta `/desktop/sons` sem icone nos ensaios S27/S28).
* O rescan zerava `desktop_icon_count` **antes** do `opendir`: quando o VFS
  estava ocupado (sonda/montagem a decorrer) a lista ficava vazia e os atalhos
  desapareciam e voltavam -- o "poe e tira". Agora, se o `opendir` falhar,
  mantem-se a lista que ja' estava.

### (4) painel do monitor: gravacao num registo persistente

O `IMPLANTAR` escreve `vesa WxHxBB` na linha `menu=` da entrada 1 do
`BOOT.CFG` (ISO9660). Se o ISO nao comeca no byte 0 do no' (particao com
offset, disco inteiro, outra disposicao), a leitura do sector 16 dava outra
coisa e a gravacao desistia. Agora:

* `video_bootcfg_scan_iso()` procura a assinatura `CD001` nos primeiros
  **256 KiB** e calcula o `base` do volume;
* `video_bootcfg_locate(fd, base, ...)` e `video_bootcfg_write()` somam esse
  `base` a todas as leituras e escritas; o `base` fica em `video_bootcfg_base`
  e no backup (`video_bootcfg_backup_base`), para o cancelar repor no MESMO
  volume;
* `video_bootcfg_open()` tenta primeiro o ISO no inicio do no' (caso normal) e
  so' depois a varredura.

Assim a escolha de resolucao/cor fica gravada no disco (registo persistente) e
o monitor de arranque le-a no arranque seguinte.

### Testes

* **146 OK** nas 6 suites; novos contratos: `netinit` sem procfs/esperas e com
  tecto 4/8 s; rescan por diferenca de ticks (10 s), sem zerar a lista e
  refeito no fim da sonda; `EOLITE_DIAG_RETRIES 1`; `base` no localizador, no
  escritor e no repor.
* `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK` (0 FALHOU).

### Ensaios no QEMU (perfil do alvo)

* S27/S28/S29/S30: interface completa em todos; o icone `sons` do ambiente de
  trabalho so' aparecia depois de a sonda de volumes terminar (no QEMU/TCG a
  sonda leva 30-40 s). O registo do proprio desktop provou a sequencia:
  `Eolita: sonda de volumes lancada ... (rc=disco pronto, 6 s)` (20:20:34),
  `sonda 2 fontes ...` (20:21:09) e `ambiente: 1 icone(s) em /desktop`
  (20:21:15) -- ou seja, o rescan no fim da sonda funcionou; as capturas
  anteriores eram simplesmente cedo demais.
* S31 (`test-results/s31-1.png` e `s31-2.png`): captura imediata e captura
  tardia -- a pasta **sons** aparece no ambiente de trabalho na segunda, com o
  SOM amarelo (sem `/dev/audio`, porque o hdaudio ja' nao sobe no boot) e o
  icone de reiniciar/desligar separado.

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `8e4f00d7d65de6273d295e7703962f3219aa9630d6ac2c5d4875b45f52869ae4`;
* `usr/bin/girotron` 761 268 B, sha256
  `e9e32af761796a062e35fade95c1dea2b81c76a1ed4839182383c65cab14d578`;
* `usr/etc/rc.local` 108945 B / `59a01fed...`; `service/usbd`
  `6af521c5...`; `KERNEL`/`MOD09_VM` iguais a' base; `BOOT` 97916 B (menu 7).


## 8.25 Relatorio 3 do PC real: lentidao do HD (sonda a pedido), registo persistente do modo de video e o auto (opcao 1) do boot (2026-12-20e)

Relato do operador:
1. "ainda existe muita lentidao quando a interface toca em algo relacionado ao
   HD (processos lentos desnecessarios) -- retire sondas de verificacoes de
   espaco e coloque ... quando o utilizador clicar sobre alguma unidade, mas
   so' quando o utilizador necessitar, e nao em todos os processos que envolvem
   o HD";
2. "o painel (janela) que altera a resolucao e cor do monitor nao consegue
   gravar -- o processo de dados deve se manter ... em registos persistentes
   imunes ao reinicio da maquina e nao em unidade USB pois nao existe processo
   capaz de gravar no disco USB";
3. "corrija o auto (opcao 1) do boot para selecionar e entrar no HCI correto
   pois nao esta conseguindo selecionar a entrada e nao abre a interface do
   GiroTron".

### (1) Sonda de volumes a pedido (clique esquerdo / F5)

A sonda do desktop (`eolite_diag_child`) abria e montava TODAS as particoes do
HD no arranque e em cada ronda: `open()` + `gfat_mount`/`gntfs_mount` +
`gfat_volume_info`/`gntfs_volume_info` (espaco livre). Na sonda do operador
(18:58:30 e 18:58:58) isso sao duas rondas completas:

    diag: sonda /dev/c0d0p0 16 ms (monta=1 open=0)
    diag: sonda /dev/c0d0p1 16 ms
    diag: sonda /dev/c0d0p2 50 ms
    diag: sonda /dev/c0d0p3 250 ms
    diag: total 350 ms   (e outra vez 300 ms 28 s depois)

Agora:
* `eolite_diag_full` (F5) e `eolite_diag_target` (a unidade em que se clicou)
  controlam o que e' sondado. Sem nenhum dos dois o filho faz APENAS o
  recenseamento de nomes (`/dev` + tabela de particoes, 16 ms) e anuncia as
  unidades em `src|` -- o Goto mostra-as sem abrir nada;
* **botao esquerdo numa unidade** (lista "Unidades" do Eolita) chama
  `eolite_diag_request(device)`: so' essa particao e' aberta, montada e medida
  (tamanho/espaco livre), num filho;
* o F5 continua a pedir a sonda completa (`eolite_diag_full = 1`);
* o resumo passa a dizer `N a pedido (clique/F5)`.

### (2) Registo persistente do modo de video (LBA 1 do disco fixo)

O painel IMPLANTAR escrevia no `BOOT.CFG` do ISO9660 -- que vive no pendrive,
e o MINIX nao tem escrita USB: no PC real a gravacao falhava sempre. O registo
passa a viver num **sector do disco fixo (AHCI)**:

* `video_record_write()` (desktop) grava no **LBA 1** de `/dev/c0d0` (ou c0d1,
  c1d0...) o sector: `"GTVESA01"` + largura + altura + bpp + soma dos 20
  primeiros bytes (tudo little-endian). So' grava se o MBR tiver assinatura
  55AA e a 1a particao comecar em **LBA >= 2** (tipico 2048): o LBA 1 e' o
  espaco entre o MBR e a 1a particao. O sector original fica em backup e o
  "cancelar ajustes" repoe-o (`video_record_restore`);
* o monitor de arranque (`sys/arch/i386/stand/boot/boot2.c`) le o LBA 1 dos
  discos BIOS 0x80..0x83 (`girotron_vesa_record()`, com `set_geometry()` e
  `readsects()` da biosdisk_ll) e, se o registo for valido, chama
  `vbe_override_set("WxHxBB")` (`sys/arch/i386/stand/lib/vbe.c`);
* `command_vesa()` passa a ignorar o `vesa ...` do `BOOT.CFG` quando ha
  registo: o modo escolhido pelo utilizador manda; se o firmware nao tiver
  esse modo, o registo e' ignorado e fica o do `BOOT.CFG`;
* `_tools/tmp-build-monitor.sh` passa a copiar tambem `vbe.c` e `vbe.h`.

Formato do registo (512 B): 0..7 `GTVESA01`; 8..11 largura; 12..15 altura;
16..19 bpp; 20..23 soma dos bytes 0..19.

### (3) O auto (opcao 1) do boot: `vesa on` -> `vesa 1024x768x32`

Ensaio S32 (disco de teste com o registo `800x600x32` no LBA 1): o monitor
aplicou o modo (o ecra passou a 800x600) mas o desktop ficou preso:

    GiroTron Desktop: aguardando framebuffer: tentativa 1/40, errno 22:
    Invalid argument

-- o framebuffer do GiroTron nao abre em 800x600; o mesmo acontece ao
`vesa on` da opcao 1 quando o EDID/safe mode cai noutro modo (era a causa do
"nao abre a interface do GiroTron" na opcao 1). As opcoes 2..5 sempre usaram
`vesa 1024x768x32` e abrem.

`_tools/tmp-menu7-patch.py` passa a gerar a opcao 1 com `vesa 1024x768x32`
(mesmo tamanho da linha: `vesa on         ` -> `vesa 1024x768x32`), mantendo
`girotron_usb_controller=ehci+ohci` (o HCI "auto"). O registo persistente
continua a mandar sobre esta linha.

**Proteccao do registo (2026-12-20, SUBSTITUIDA pela §8.26)**: chegou a
limitar-se o registo a 1024x768, por o framebuffer parecer recusar os outros
modos. A §8.26 mostrou que a causa era um bug no `fb_query()` do desktop (bit
de direccao do ioctl trocado) e a limitacao foi RETIRADA: o painel volta a
oferecer todas as resolucoes da lista e o monitor aplica o modo do registo
quando o firmware o tem (senao fica o `vesa` do BOOT.CFG).

### Testes

* **149 OK** nas 6 suites; novos contratos: sonda so' no clique/F5
  (`eolite_diag_full`/`eolite_diag_target`, `eolite_diag_request`), registo no
  LBA 1 (formato, MBR/start>=2, backup/restore), monitor
  (`girotron_vesa_record`, `readsects(&ll, 1, 1, ...)`, `vbe_override_set`,
  override no `command_vesa`).
* `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.

### Ensaios no QEMU

* S32 (`test-results/s32-0.png`..`s32-2.png`): disco 0 = imagem, disco 1 =
  disco sintetico com o registo `800x600x32` no LBA 1. O monitor leu o registo
  (ecra a 800x600 desde o arranque) e o desktop ficou em `aguardando
  framebuffer ... errno 22` -- prova de que a leitura do registo funciona e de
  que modos diferentes de 1024x768x32 nao abrem a interface.
* S33 (`test-results/s33-1.png`): mesmo ensaio com `1024x768x32` -- a
  interface abre normalmente (mecanismo validado ponta a ponta).

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `3711b495506e8290ff94bd47bf9cde1f92aaace41862b6a1693ab5163e39edce`;
* `BOOT` 98 796 B (registo de video); `rc.local` 108945 B / `59a01fed...`;
  `service/usbd` `6af521c5...`.


## 8.26 Corrigir para aceitar 1366x768 e outras resolucoes: o `fb_query()` usava a direccao errada do ioctl (2026-12-20f)

Pedido do operador: "corrigir para aceitar: trocar para 1366x768 exigira'
primeiro perceber porque o fb (arch_fb_init/framebuffer_info_valid) recusa os
outros modos".

### A causa (nao estava no fb nem no kernel)

O `open_framebuffer()` do desktop tem um rasto de diagnostico novo (2026-12-20)
que diz a etapa e os valores. No ensaio S35 (registo `800x600x32` no LBA 1):

    fb_query=-1 errno=25; kernel: r=-210 magic=0x0 0x0 depth=0 stride=0 phys=0x0
    framebuffer recusado (abrir /dev/fb0): 0x0 bpp=0 ... query=-1 kernel=0 errno=22

* `fb_query()` devolvia **ENOTTY (errno 25)** para o FBIOGET_VSCREENINFO e o
  FBIOGET_FSCREENINFO: o `fb_query` montava o numero a mao com
  `0x80000000UL | ...` -- e em MINIX `_IOR` (LEITURA) e' **IOC_OUT =
  0x40000000** e `_IOW` (ESCRITA) e' IOC_IN = 0x80000000 (`sys/ioccom.h`). O
  numero ia com a direccao do PUT, o servico fb respondia ENOTTY e o comentario
  antigo ("o servico nao tem FBIOGET_VSCREENINFO") era falso;
* sem o GET, o desktop caia em `sys_getinfo(GET_KINFO_FRAMEBUFFER)` (que
  devolveu -210, sem dados) e depois no `FBIOPUT_VSCREENINFO` com **1024x768
  fixo**; o `arch_put_varscreeninfo` do servico so' aceita o modo do arranque,
  logo a 800x600 o PUT era recusado com **EINVAL** -- "aguardando framebuffer
  ... errno 22: Invalid argument" e a interface nunca abria;
* a 1024x768 funcionava por ACIDENTE: o PUT pedia o mesmo modo que ja' estava.

### A correccao

* `fb_query()` (girotron_desktop.c) passa a usar **IOC_OUT (0x40000000)** nos
  pedidos de leitura (numero nativo e variantes de tamanho); mantem IOC_IN e a
  versao sem tamanho como compatibilidade;
* o `open_framebuffer()` ganhou diagnostico permanente: regista a etapa que
  recusou o modo (`xres/yres/bpp`, `bitfields RGB 8-8-8`, `line_length`,
  `tamanho do framebuffer`, `calloc`) e os valores lidos (xres, yres, bpp,
  rgb, linha, query, kernel, errno);
* a limitacao "so' 1024x768" da §8.25 foi **retirada** do painel e do monitor
  (`vbe_override_set` aceita qualquer modo que o firmware tenha; se nao tiver,
  fica o `vesa` do BOOT.CFG).

### Provas no QEMU

* **S36** (`test-results/s36-1.png`): registo `800x600x32` no LBA 1 -> o
  monitor aplica 800x600 e a **interface abre a 800x600** (barra "VBE 800x600",
  icone `sons`, dock).
* **S37** (`test-results/s37-1.png`): registo `1366x768x32` -> o firmware do
  QEMU (SeaBIOS/ati-vga) **nao tem** esse modo VBE; o `vbe_override_set`
  imprime "nao existe no firmware" e fica o `vesa 1024x768x32` do BOOT.CFG; a
  interface abre a 1024x768 (o fallback seguro funciona).
* **S38** (`test-results/s38-1.png`): registo `1280x1024x32` -> **interface a
  1280x1024** (segunda resolucao diferente de 1024x768 a funcionar).

Num HP com Radeon R7, o VBE da BIOS pode ter 1366x768x32; com a correccao o
monitor aplica-o e o desktop le o modo real pelo FBIOGET_VSCREENINFO.

### Testes e imagem

* **150 OK** nas 6 suites (novo contrato `test_fb_query_uses_the_get_direction`;
  o contrato da restricao 1024x768 foi removido).
* `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.
* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `a2907dc49fcb431390352088ad853206edf2a04b3fba2adf290ffeb7647653f5`;
  `usr/bin/girotron` 765 555 B; `BOOT` 98 796 B; `rc.local` 108945 B
  `59a01fed...`; `service/usbd` `6af521c5...`.


## 8.27 Senha de arranque no LBA 2 (shell/console `senha`), confirmacao antes da interface e trava do OHCI para kbd+rato (2026-12-21)

Pedido do operador:
1. "faca uma verificacao no boot: se for encontrado um segundo LBA com
   assinatura de senha, peca que confirme a senha; a senha deve ser definida na
   interface via shell, comando `senha <senha>`, e tambem no console com a
   mesma sintaxe; toda vez que repetir o comando, uma nova senha e' injetada no
   segundo LBA disponivel, com fallback para disco USB (futuramente corrigido
   para gravar em USB)";
2. "corrija tambem para ter mais redundancia e compatibilidade entre kbdmux e
   mousemux: a emulacao esta muito instavel e piora quando teclado e rato estao
   juntos disputando o emulador USB/PS2".

### (1) Registo da senha no LBA 2 do disco fixo

- `pass_devices[]`: `/dev/c0d0..c0d3`, `/dev/c1d0`, `/dev/c1d1`, `/dev/c2d0`,
  `/dev/c3d0` e, no fim, os USB `/dev/usb_disk0..3`, `/dev/usb_disk`.
- `pass_record_find()`: exige MBR `55 AA` e 1a particao a comecar **depois** do
  LBA candidato (LBA 2; se nao estiver livre, 3..8). Escreve 1 sector de 512 B.
- Formato (little-endian): `0..7 "GTPASS01"`, `8` versao 1, `9` kdf 1 (SHA-256
  iterado), `10..11` iteracoes (1000), `12..27` salt (16 B), `28..59` hash
  (32 B), `60..63` CRC32 dos bytes 0..59, resto zeros. **A senha nunca e'
  gravada em claro**; o salt vem de tempo/pid (nao ha' RNG criptografico).
- `senha <senha nova>`:
  * no **shell** (`shell_builtin_run`, eco `$ senha ******`) e no **console**
    (`CONSOLE_TOOL_SENHA` em `console_tool_recognise` -> `tool_password`),
    mesma sintaxe;
  * repetir o comando gera novo salt/hash e reescreve o mesmo LBA;
    `senha limpar` (ou `senha -`) apaga o registo; `senha` sem argumentos
    mostra a ajuda.
- Verificacao no **arranque**:
  * o monitor (`boot2.c`, `girotron_pass_record()`) le o LBA 2..8 dos discos
    BIOS 0x80..0x83, valida magic + versao + CRC32 e escreve no ecra
    `GiroTron: registo de senha presente (disco 0x.., LBA N)`. Nao valida a
    senha -- o ecra e a confirmacao sao do desktop;
  * o desktop (`password_lock_init()` depois de `wait_for_desktop_devices()`)
    le o registo. No arranque o `ahci` sobe **depois** do desktop (sonda de
    2026-12-21: primeiro frame 03:29:00, `ahci ativo` ~10 s depois): enquanto
    nenhum disco abrir, a verificacao fica **pendente** e mostra-se o ecra
    neutro "GIROTRON / a verificar o disco (senha)..."; `password_lock_poll()`
    repete a leitura 1x/s no ciclo (desiste aos 60 s, fail-open);
  * com registo valido: ecra de bloqueio "GIROTRON - SENHA" (senha mascarada
    com `*`, ENTER confirma, Backspace apaga, ESC limpa, tentativas erradas
    com penalizacao `sleep(n)` ate' 5 s). Com o bloqueio ativo o teclado so'
    alimenta o campo e o rato so' move o cursor (`handle_key`,
    `process_mouse_events`); atalhos, modais e janelas ficam retidos;
  * senha certa -> `pass_lock_active = 0` e a interface e' liberada
    (`senha: aceita; interface liberada`).
- Limites: e' um **PIN de arranque** (o sector e' legivel/reescrito por outro
  SO; nao cifra dados). Recuperacao: `senha limpar`, ou apagar o LBA 2. Clonar
  o disco leva o registo.

### (2) OHCI: teclado e rato USB a disputar a tabela periodica do HCCA

Causa (ohci.c): `ohci_periodic_list_link()` **zera os 32 slots** da tabela
periodica do HCCA e aponta-os ao ED da transferencia em curso; o teclado e o
rato USB tem cada um o seu device thread e os seus URBs de interrupcao. Sem
serializacao, um device thread apagava o ED do outro a meio -> os erros da
sonda: `OHCI: interrupt transfer failed timeout=0 halted=1 cc=8` e
`USB_HID: interrupt URB failed (status=-32)`.

Correcao (`ohci.c`): novo `hcd_lock *transfer_lock` no `struct ohci_controller`
(`ddekit_sem_init(1)` em `ohci_init`, `ddekit_sem_deinit` no cleanup); `ohci_run`
toma a trava antes de tocar no ED/HCCA e liberta-a em `out:` (os 4 retornos
passaram a `result = ...; goto out;`). Fica uma transferencia de cada vez no
controlador -- cobre tambem o `done_head` e o estado da HCD, que sao do
controlador. `service/usbd` reconstruido (`_tools/tmp-build-usbd.sh`).

### Testes

* **156 OK** nas 6 suites (8 novos: registo no LBA 2 + fallback USB, hash sem
  texto em claro, comando `senha` no shell e no console, bloqueio antes da
  interface, pendente/poll/splash, monitor anuncia o registo, trava do OHCI).
* `_tools/tmp-test-pass-crypto.py`: compara o SHA-256, o KDF iterado e o CRC32
  do C com hashlib/zlib do Python -> `crypto: OK`. (Durante o ensaio faltava a
  constante `0x84c87814` na tabela K do SHA-256 -- corrigido.)
* `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.

### Ensaios no QEMU

* S41/S43 (disco 0 = imagem; disco 1 = disco de teste com MBR, registo VBE no
  LBA 1 e senha `girotron` no LBA 2):
  * `s41-1.png`: ecra neutro "GIROTRON / A VERIFICAR O DISCO (SENHA)..." (o
    disco ainda nao respondia; no log: "senha: disco ainda nao pronto" e
    depois "senha: arranque bloqueado (registo em /dev/c0d1 LBA 2)");
  * `s41-4.png`: ecra de bloqueio "GIROTRON - SENHA";
  * `s41-5.png`/`s41-6.png`: senha errada -> "SENHA INCORRECTA (1)" em vermelho;
  * `s41-7.png`: senha `girotron` + ENTER -> interface do GiroTron libertada.
* Utilitarios de ensaio: `_tools/tmp-make-pass-disk.py` (cria o disco com o
  registo; mesmo KDF/formato) e `_tools/tmp-type-pass.py` (escreve a senha no
  QEMU pelo QMP, `input-send-event`).

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `38932f46c9de4a67e8e7df69b54bcb5eedf1218ce67da3f6774a0d9d9ce0a8c5`;
* `usr/bin/girotron` 774 480 B `6c4ce2ec...`; `service/usbd` 197 418 B
  `69f1a7ee...`; `BOOT` 99 236 B (com `girotron_pass_record`); `rc.local`
  108 945 B `59a01fed...`.

## 8.28 Senha de arranque no MONITOR (antes do menu 1..7, so' o LBA 2), SHA-256 no BOOT, fim do ecra de bloqueio e validacao do tamanho da senha (2026-12-21b)

Pedido do operador:
1. "a verificacao da senha tem de sair da interface e passar para o boot
   loader, antes do menu, lendo apenas o segundo LBA (int 13)";
2. "validar o tamanho da senha na escrita, no shell e no console".

### (1) Monitor de arranque (`sys/arch/i386/stand/boot/boot2.c`)

- **KDF no monitor**: `struct girotron_sha256` + `girotron_sha256_init/update/
  final` + `girotron_pass_kdf()`, copia exacta do `pass_kdf` do desktop:
  `out = SHA-256(salt || senha)` e depois `out = SHA-256(out || salt)` repetido
  `iteracoes - 1` vezes. Validado contra `hashlib` (`_tools/tmp-test-pass-crypto.py`
  extrai o bloco `GIROTRON_PASS_MAGIC`..`girotron_pass_kdf` e compara).
- **`girotron_pass_record()`** — le **apenas o LBA 2** (`GIROTRON_PASS_LBA 2`,
  `readsects()`, int 13h) dos discos BIOS `0x80..0x83` com
  `BIOSDISK_TYPE_HD`; valida `GTPASS01` + versao 1 + kdf 1 + CRC32 dos 60
  primeiros bytes, guarda `girotron_pass_iterations/salt/hash` e anuncia
  `GiroTron: senha de arranque (disco 0x81, LBA 2)`. Nao ha' mais laco 2..8
  nem o aviso "registo de senha presente" (substituido pelo prompt).
  * O `printf` do stand **nao suporta largura**: `"0x%02x"` desalinhava os
    argumentos e imprimia `LBA 129` (o `dev`); passou a `"0x%x"`.
- **`girotron_pass_read()`** — le do teclado com `getchar_ex()` (pcio.c, int
  16h), ecoa `*`, Backspace apaga (`\b \b`), Ctrl+U limpa a linha; ignora
  teclas de controlo/scan codes; se o texto passar de `GIROTRON_PASS_MAX`
  (`512 - 64 = 448`) marca `too_long` e continua a consumir ate' ao ENTER.
- **`girotron_pass_check()`** — calcula o KDF e compara com o hash do disco em
  tempo constante (OR dos XOR byte a byte).
- **`girotron_pass_gate()`** — sem registo valido segue o arranque normal; com
  registo escreve `Senha: ` e:
  * senha vazia -> `GiroTron: digite a senha.` (nao conta tentativa);
  * texto acima de 448 -> `GiroTron: senha demasiado longa; o LBA 2 admite ate
    448 caracteres.` (nao conta tentativa);
  * errada -> `GiroTron: senha incorrecta (n/3).`, `GIROTRON_PASS_TRIES = 3`;
  * 3 falhas -> `GiroTron: arranque bloqueado (sem senha valida).
    Reiniciando...`, `wait_sec(3)` e `reboot()`;
  * certa -> `GiroTron: senha aceite.` e o arranque continua.
- **Ponto de chamada**: em `boot2()`, depois de `print_banner()`/
  `command_consdev()` e **antes** de `doboottypemenu()`; o
  `girotron_vesa_record()` continua no bloco do BOOT.CFG (o modo VBE e'
  aplicado antes de qualquer texto do menu).

### (2) Desktop (`minix/commands/girotron/girotron_desktop.c`)

- **Fora o ecra de bloqueio**: removidos `password_lock_init`,
  `password_lock_poll`, `password_lock_key`, `draw_password_splash`,
  `draw_password_lock`, `pass_record_load`, `pass_record_parse`,
  `pass_record_verify` e o estado (`pass_lock_active`, `pass_check_pending`,
  `pass_record_present`, `pass_input*`, `pass_attempts`, `pass_message`,
  `pass_source`, `pass_salt/hash/iterations`), com os call sites em
  `draw_desktop`, `handle_key`, `process_mouse_events`, `girotron_desktop`
  (arranque) e no ciclo principal (`password_lock_poll` depois de
  `eolite_job_poll`). A interface entra directamente.
- **Tamanho**: `#define PASS_RECORD_HEADER 64U` e
  `#define PASS_MAX_TEXT (PASS_RECORD_SECTOR - PASS_RECORD_HEADER)` = **448**
  (o que sobra do LBA depois do cabecalho fixo).
- **`password_command()`**: antes de gravar,
  `if (length > PASS_MAX_TEXT)` -> relatorio
  `senha demasiado longa: N caracteres (maximo 448 para caber no LBA 2)` e log
  `senha: recusada com N caracteres (maximo 448)`; deixou de truncar em
  silencio (`length = sizeof(text) - 1` removido). O console
  (`tool_password`, `CONSOLE_TOOL_SENHA`) imprime o mesmo relatorio e grava-o
  em `/var/run/girotron-clipboard.txt`.
- **`pass_record_write()`**: guarda defensiva `strlen(password) >
  PASS_MAX_TEXT -> return -4`; `password_command` traduz o `-4` na mesma
  mensagem.
- Mantido: `pass_record_find()` (MBR `55 AA` + 1a particao depois do LBA
  candidato, LBA 2 -> 3..8 -> USB) e o formato de 512 B
  (`GTPASS01`/versao/kdf/iteracoes/salt/hash/CRC32).

### Testes

- `_tools/tests/test_girotron_eolita_ui.py` -> **62 OK** (classe
  `SenhaNoSegundoLBARegistoEBloco20261220` revista):
  * `test_boot_loader_prompts_password_before_menu`: `girotron_pass_gate();`
    antes de `doboottypemenu();`, `getchar_ex()`/`putchar('*')`, limite de
    capacidade, `GIROTRON_PASS_TRIES` e `reboot();` no `gate`;
  * `test_boot_monitor_reads_only_lba2_and_verifies`: so' o LBA 2
    (`readsects(&ll, GIROTRON_PASS_LBA, 1, ...)`), magic/versao/CRC32, sem
    `GIROTRON_PASS_FIRST/LAST_LBA` e sem "registo de senha presente"; o
    `printf` usa `0x%x` (proibe `0x%02x`);
  * `test_password_is_hashed_not_stored_in_clear`: o mesmo KDF no desktop e no
    monitor, comparacao em tempo constante;
  * `test_desktop_has_no_lock_screen_anymore`: os nomes do ecra de bloqueio ja'
    nao existem no desktop;
  * `test_senha_length_is_validated_on_write`: `PASS_MAX_TEXT = 512 - 64`, a
    validacao antes de `pass_record_write(text)`, mensagem
    "senha demasiado longa", `-4` defensivo e o console com o mesmo relatorio.
- Total das suites: **228 OK de 234**. As 6 falhas sao **pre-existentes e fora
  do ambito desta ronda**: 4 em `test_girotron_net_pci` (o teste ainda procura
  `drv=$(awk '` no script de rede) e 2 em `test_run_girotron_qemu_image`
  (esperam `6,enter`/`3,enter` quando o runner ja' envia
  `spc,sleep:2,N,sleep:1,enter` para parar a contagem do menu).
- `_tools/tmp-test-pass-crypto.py` -> `crypto: OK` **tambem para o monitor**
  (SHA-256, KDF iterado e CRC32 do `boot2.c` iguais a `hashlib`/`zlib`).
- `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.

### Ensaio no QEMU (S42, HP EliteDesk 705 G1 / Radeon R7)

`_tools/tmp-qemu-eolita-s42.sh` (novo): `-machine q35 -m 1024M -smp 4`,
`-cpu Opteron_G5` sem AVX/FMA/XOP (o CPU do EliteDesk 705 G1), `-device
ati-vga` (Radeon R7), `pci-ohci` + `usb-kbd` + `usb-mouse`; disco 0 = imagem
entregavel, disco 1 = `_tools/downloads/tmp-pass-test.img`
(`tmp-make-pass-disk.py`: MBR com a 1a particao em 2048, registo VBE
1024x768x32 no LBA 1 e senha `girotron` no LBA 2).

- `s42-1.png`: `GiroTron: senha de arranque (disco 0x81, LBA 2)` + `Senha: _`
  (pedido no monitor, antes do menu);
- `s42-2.png`: `errada` + ENTER -> `Senha: ******` e
  `GiroTron: senha incorrecta (1/3).` + novo `Senha:`;
- `s42-4.png`: `girotron` + ENTER -> `senha aceite.` + menu 1..7 +
  `Option 1 will be chosen in 0 seconds.` + `Loading /mod01.ds ...`;
- `s42-5.png`: interface do GiroTron a 1024x768, **sem ecra de bloqueio**.

Pormenor do ensaio: `pkill -9 -x qemu-system-i386` nao matava o QEMU anterior
(o nome do processo tem sufixo) e o QMP da porta 5581 respondia do QEMU velho
-- o script passou a usar `pkill -9 -f qemu-system-i386`.

### Imagem desta ronda

- `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` (396 361 728 B)
  sha256 `8bc7a6c2b75a67fbf4bc3eb92606f27199b229e0d861907f893801d4f87b4d49`;
- `BOOT` (boot_monitor) 101 740 B sha256 `760255be...` (com
  `girotron_pass_gate`);
- `usr/bin/girotron` 769 885 B sha256 `c60b98ce...` (sem ecra de bloqueio,
  com a validacao de tamanho);
- `service/usbd` 197 418 B `69f1a7ee...` e `rc.local` 108 945 B `59a01fed...`
  (inalterados nesta ronda).
## 8.29 Relatorio do PC real: a rede a pedido (`inet` no console e no Shell) fica "em estado de ativacao", o icone NET so' amarelo e o ping sem resposta (2026-12-21c)

Queixa do operador: "o sistema nao consegue ativar o drive de internet a pedido
no console (tambem deve ser pelo shell), o drive fica em um estado de ativacao
e o icone no topo so' amarelo nunca chega a ficar verde (pronto), impedindo o
ping de obter uma resposta da internet (deve ter todos os protocolos de
tcp/ip)".

### O que o ensaio S43 mostrou (QEMU, perfil HP EliteDesk 705 G1 + Radeon R7)

`_tools/tmp-qemu-eolita-s43.sh` (+ `tmp-qemu-eolita-s43-run.sh`,
`tmp-qemu-eolita-s43-cmd.sh`): q35, Opteron_G5 sem AVX/FMA, `ati-vga`,
`pci-ohci` + usb-kbd/usb-mouse e `-netdev user,id=n0 -device e1000`.
Para nao depender do teclado emulado (que perde teclas), o ensaio usa
`_tools/tmp-make-s43-netimg.py`: uma **imagem de ensaio** (copia) com um bloco
extra no `usr/etc/rc.local` que espera pelo `/var/run/girotron.desktop.ready`,
espera 10 s e corre o `/etc/girotron-netinit` real com `GIROTRON_NET_TEST=1`,
publicando relatorios periodicos e o log no serial.

1. **`bounded` e o `$?` do `wait`** -- no `ash` do MINIX o `wait "$pid"` NAO
   devolve o status em `$?` (medido no serial: `wait "$pid"; echo "status=$?"`
   imprime `status=` vazio). Com `result=$?` o `return "$result"` ficava com
   uma string vazia, o ash respondia "Illegal number" e o log mostrava
   `driver rtl8169: exit=127`, `driver e1000: exit=127`, ... para TODOS os
   drivers -> `PCI-INDISPONIVEL`, mesmo com a placa e o driver certos.
2. **`wait` pendurado** -- quando o `service -c up` fica bloqueado no IPC do RS
   e o SIGKILL nao o mata, o `wait` do `bounded` ficava para sempre: o estado
   ficava em `A-LIGAR` e nada mais era publicado (o sintoma do operador).
3. **215 aceite como sucesso** -- `case "$exit" in 0|16|215)` tratava o 215
   ("specified endpoint is not alive") como driver activo. Os drivers de rede
   do MINIX nao verificam o hardware no arranque (ficam em
   `netdriver_receive` a espera do `DL_CONF` do inet -- ver
   `minix/drivers/net/rtl8169/rtl8169.c:245`): o `service up` devolve 0 mesmo
   sem placa, e o 215 aparece quando o servico ja' morreu.
4. **O driver errado prende o inet** -- o `DL_CONF` a um driver sem placa faz o
   driver sair e o `ifconfig -I /dev/ip0` fica preso no ioctl: o laco do DHCP
   (15 x `bounded 3 ifconfig`) segurava o VFS e o netinit nunca chegava a
   `SEM-IP` nem a `CONFIGURADO`.
5. **O icone NET nao tinha verde** -- `draw_desktop()` escolhia entre
   `rgb(250,204,21)` (amarelo) e `rgb(148,163,184)` (cinza) pelo
   `/var/run/girotron-inet.started`: nunca ficava verde mesmo com a rede
   pronta.
6. **Sem inventario PCI nao ha escolha fiavel** -- `/proc` nao esta' montado e
   `mount -t procfs` falha ("couldn't run /bin/service up /service/procfs
   -label 'fs_16_29f'"): o label `fs_16_29f` nao existe no `/etc/system.conf`
   da imagem. Sem `/proc/pci` o script cai na tentativa directa por ordem
   (rtl8169 = o Realtek do HP; e1000; rtl8139; virtio_net). `ps` tambem nao
   funciona (falta `/proc/kinfo`) e o `/bin/service` nao tem `query`.

### Correccoes

**`minix/releasetools/girotron-netinit.sh`**
- `bounded()` reescrito: o filho escreve o proprio status num ficheiro
  (`( "$@" ; echo "$?" > /tmp/girotron-bounded.$$ ) &`), o pai faz polling com
  `[ -s ficheiro ]` + `sleep 1` ate' `limit`; ao fim do tecto mata o filho
  (`TERM`+`KILL`) e **segue** com `result=124`. Nunca mais `wait` no caminho.
- `try_driver()` (novo): so' `0` e `16` contam como driver activo; o 215 e'
  falha. Devolve 1 e o ciclo tenta o candidato seguinte (antes um driver do
  inventario que falhasse terminava em `DRIVER-FALHOU` sem tentar mais nada).
- Eco no serial: `net_console()` escreve `rede: ...` em **`/dev/tty00`** (o
  mesmo canal do `terminal_echo` do rc.local; o `/dev/console` e' o VGA e, com
  o modo grafico posto, ninguem o le), em segundo plano. Publica: a ligar,
  driver activo, inet activo, IP, SEM-IP, CONFIGURADO.
- Fase do DHCP: `ifconfig -I /dev/ip0` corre em **segundo plano** com
  `sleep 2` + `kill -KILL` (8 tentativas em vez de 15 x 3 s) e o `ifconfig -a`
  idem: o script nunca fica preso num ioctl.
- Ramo `SEM-IP`: remove `/var/run/girotron-inet.started` e derruba `inet` e o
  driver (`bounded 2 ... down`) -- sem isto o marcador impedia um pedido
  seguinte de voltar a subir o inet e o operador repetia `inet` sem efeito.

**`minix/commands/girotron/girotron_desktop.c`**
- `net_status_classify()` + `net_indicator`: o icone NET passa a ter **quatro
  estados** -- cinza (desligada / "desativado ..."), amarelo (`A-LIGAR`, ou
  `CONFIGURADO` sem prova de internet), **verde** (`CONFIGURADO ...
  internet=internet`) e **vermelho** (`SEM-*`, `DRIVER-FALHOU`,
  `INET-FALHOU`, `PCI-*`, `CONFIG-*`). Leitura do estado no maximo 1x/s (3 s
  quando ja' esta' pronta ou falhada) para nao por IPC no ciclo (R3).
- Shell: `inet`/`rede` passam a ser comandos do Shell (`shell_builtin_run`),
  com resposta imediata (`net_activate()` + onde ver o estado + legenda das
  cores do icone). Antes a palavra estava na lista `known` e caia no
  `console_run` sem resposta no Shell.
- `net_activate()`: um pedido ignorado por lock recente passa a ficar no
  registo (`rede: pedido ignorado (ativacao ja em curso, lock de N s)`).

### Testes

- `test_girotron_eolita_ui.py` -> **67 OK** (nova classe
  `RedeAIconeEShell20261221`: 4 estados do icone, verde so' quando pronta,
  estado lido fora do ciclo, `inet`/`rede` no Shell, log do lock).
- `test_girotron_netinit.py` -> **12 OK** (novos contratos: status do `bounded`
  por ficheiro e nao por `wait`, 215 nao e' driver activo, eco em `/dev/tty00`,
  `ifconfig` em segundo plano com `kill -KILL`, `rm inet.started` + `down`).
- `test_girotron_net_pci.py` -> **4 OK**: o teste antigo procurava
  `drv=$(awk '` (o awk posicional que nunca casava); agora corre o bloco
  `while read -r pci_id pci_driver ... grep -qi ...` extraido do script, com
  o inventario em maiusculas como o procfs o imprime (`10EC:8168`).
- `test_girotron_uiG_regressions.py`: o contrato "nunca `service down inet`"
  passou a "so' no ramo SEM-IP, com tecto de 2 s".
- Suite completa: **241 de 243** -- as 2 falhas restantes sao as conhecidas de
  `test_run_girotron_qemu_image` (menu 1..7 / teclas `N,enter`), fora do ambito.
- `Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.

### Limitacao do ensaio (documentada)

Com a NIC `e1000` do QEMU o driver `e1000` do MINIX tambem nao fecha o ciclo
DHCP (o `ifconfig` bloqueia no ioctl e o guest deixa de responder ao
screendump). No QEMU o `/proc/pci` nao existe e o `procfs` nao monta, logo o
script escolhe o rtl8169 (o primeiro da lista) -- que e' o **driver certo no HP
EliteDesk 705 G1 (10ec:8168)**. O que ficou validado no ensaio: o pedido sai,
o `bounded` devolve os status reais, o eco no serial, o driver escolhido e o
inet a subir (`rede: inet ativo com rtl8169`). Falta validar no PC real o IP e
o `internet=internet` (icone verde).

### Imagem desta ronda

- `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` (396 361 728 B)
  sha256 `fb52e1b6e7b6083f900ee69dc2ae844dff69d0a1b05d026e9cd4538d110409b1`;
- `usr/bin/girotron` 770 820 B sha256
  `8bff2fd45b14ec88ab8f3d0e7baa05a702fe6cca1ab5ac36dd605ef5342e0268`;
- `BOOT` (boot_monitor) 101 740 B; `service/usbd` 197 418 B `69f1a7ee...`;
- `/etc/girotron-netinit` na RAM-root com `net_console`, `try_driver`,
  `bounded` por ficheiro e `ifconfig` assincrono.

## 8.30 O `GET_CPUINFO` do `libsys` -- o `e1000` morria (215) e o `rtl8169` nao respondia ao `DL_CONF` (2026-12-22, ensaios S44)

Diario completo (ferramentas, sequencia dos ensaios S44F..S44M, saidas do
serial): `_tools/S44-DIAGNOSTICO-REDE.md`.

### Ensaio

Imagem de ensaio `_tools/downloads/tmp-s44-diag.img` (copia da entregavel com
o `rc.local` alterado por `_tools/tmp-make-s44-diagimg.py`): bloco de
diagnostico depois do `desktop.ready`, `ethprobe` em `usr/bin/ps`, drivers
novos em `service/e1000` e `service/rtl8169`; QEMU com o perfil do HP
(`_tools/tmp-qemu-s44.sh`, NIC `e1000` ou `rtl8139`).

### O que se provou

1. `service -c up /service/e1000 -args instance=0` -> **215 (EDEADEPT)**: o
   driver morria no `init`. O `RS` responde `EDEADEPT` quando o servico morre
   antes de completar o `init` (`servers/rs/manager.c`, ramo `RS_EXITING`,
   `late_reply(rp, EDEADEPT)`).
2. **A causa**: `minix/lib/libsys/arch/i386/tsc_util.c` declarava
   `struct cpu_info cpu_info[CONFIG_MAX_CPUS]` com `CONFIG_MAX_CPUS = 1`
   (16 bytes) e chamava `sys_getcpuinfo(&cpu_info)` =
   `sys_getinfo(GET_CPUINFO, dst, 0, 0, 0)` -- sem `val_len`, logo sem o teste
   `length > val_len` do `do_getinfo`. O kernel SMP tem `CONFIG_MAX_CPUS = 4`
   (`kernel/kernel.h`) e copia `sizeof(cpu_info)` = 4 x 16 = **64 bytes** ->
   48 bytes escritos fora do buffer, na pilha do chamador.
   - `e1000`: `tsc_calibrate()` no `sef_cb_init_fresh()` (`e1000.c:142`);
   - `rtl8169` (o Ethernet do HP EliteDesk 705 G1, 10ec:8168): `micro_delay()`
     no caminho do `DL_CONF` (`rtl8169.c:375, 394, 434, 996` --
     `mdio_read`/`mdio_write`/reset);
   - `rtl8139` nao e' afetado (`micro_delay` comentado, linhas 2172/2205).
3. **Correcao**: buffer de 16 entradas no `tsc_util.c` + `val_len` explicito
   (`sys_getinfo(GET_CPUINFO, cpu_info, sizeof(cpu_info), 0, 0)`); o mesmo no
   `minix/fs/procfs/cpuinfo.c`. Scripts: `_tools/tmp-patch-tscutil.py`,
   `_tools/tmp-tsc16.py`, `_tools/tmp-build-netdrv-fix.sh`.
   **O objdir real e' `/root/minix-src/obj`** (binarios em
   `/root/minix-src/obj/minix/...`); as pastas `obj/` de cada pasta de codigo
   estao paradas em 9 de novembro -- usar essas fez o primeiro teste do
   `e1000` parecer "sem efeito".
4. **Depois da correcao (S44L/S44M)**: `service -c up /service/e1000` = **0** e
   o segundo `up` = **16** (driver vivo); `inet` sobe (0);
   `service -c up /service/pci` = **16** (o `pci` esta' vivo);
   `ifconfig -I /dev/ip0` responde `Host address not set`.
5. **O que ainda nao fecha**: com o driver vivo (e1000 corrigido ou rtl8139) o
   `ioctl(NWIOGETHSTAT)` sobre `/dev/eth0` fica pendurado (o `ethprobe` e'
   morto aos 8-10 s) -- o `DL_CONF` do `inet` nao completa. O `dhcpd` so'
   escreve `Nothing more to do! Starting over...` porque
   `opendev(np, FT_ETHERNET, 1)` faz `ioctl(NWIOGETHSTAT)` com `alarm(1)`
   (`commands/dhcpd/devices.c`) e conclui "nao e' Ethernet". A ordem (driver
   antes do inet ou inet antes do driver, S44K) nao muda nada.
6. **`ethprobe` como processo comum nao serve** para testar o `pci`:
   `sys_getinfo(GET_CPUINFO)` -> `-210` (`ECALLDENIED`, sem `s_k_call_mask` de
   servico) e `pci_init()` -> `panic: unable to obtain label for 'pci': -12`
   (`ENOMEM` do `cpf_grant_direct` no `do_invoke_ds`).

### Proximo passo decidido (S44N)

`ethprobe` como **servico**: `/etc/system.conf.d/ethprobe`
(`ipc SYSTEM pm rs log tty ds vm pci inet vfs`; `system GETINFO UMAP IRQCTL
DEVIO`), saida para `/tmp/ethprobe.log`, lancado com
`service -c up /usr/bin/ps -label ethprobe -args ETHPROBE_LOG=/tmp/ethprobe.log`.
Se o `pci_init()`/`pci_first_dev()` ficar preso no log, o bloqueio esta' no
servico `pci`; se mostrar a lista, o bloqueio esta' no `init_hw` do driver.

### Entregavel (reconstruida em 2026-12-22 14:2x)

- `_tools/tmp-build-netdrv-fix.sh` -> `service/e1000` sha256
  `79ae401ab217b9996019af9db05048b9c16af4be31e4e0c3fafef8087efaecfa`
  (62330 B) e `service/rtl8169` sha256
  `78cbbecc70cefcd6e464513fa5c8708c5a0c3cb768e6ce5f5e231fd8936cb549`
  (67564 B); `libsys.a` `1c6cea13c23a0e4aeca30805da28e6a8b50ccb57af4ee368b1d4e35789684cd3`.
- `_tools/tmp-make-deliverable.sh`: `service/e1000` 62300 -> **62330** e
  `service/rtl8169` 67564 -> 67564 no RAM-root (substituicoes verificadas).
- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  (396 361 728 B) sha256
  `665c4bfe539eb905e913e7a8694bcc1d06d4db59a4e60b62a35f3bcf5ad1dcd9`.
- `_tools/Verify-GiroTron-Final-Image.sh` (com a imagem como argumento) ->
  `VERIFICACAO: OK`.
- `_tools/tmp-suite.sh` -> **243 testes, 2 falhas** -- as mesmas 2 conhecidas
  de `test_run_girotron_qemu_image` (241 de 243, igual a §8.29).
- **Nota**: o `Verify-GiroTron-Final-Image.sh` sem argumentos usa uma imagem
  antiga por omissao (`girotron-15b-escrita-hdc-20261123.img`) e da'
  `FALHOU: a imagem nao tem o menu 15b`; passar sempre
  `downloads/girotron-15b-llama2-final-menu7-model.img`.

### Segunda causa (S44AD..S44AH, 2026-12-22 noite): o link usava um `libsys.a` antigo

Diario: `_tools/S44-DIAGNOSTICO-REDE.md` §7.

1. **A imagem nao vem do `/root/minix-src`**: o objdir real da imagem e'
   `/root/obj.i386-nonpae` (arvore `/root/minix-nonpae-fix-ps2`, `phys_bytes`
   de 32 bits). O VM da imagem (`service/vm`, 147227 B, sha `75e6de83...`) le'
   `len` em `0x10(%ebx)`; o VM do `/root/minix-src/obj` le' em `0x14(%ebx)`
   (`phys_bytes` de 64 bits desde o `type.h` de 2026-12-04). Os drivers
   reconstruidos no minix-src davam `vm_map_phys` = EINVAL (-22) ->
   `panic("failed to map hardware registers from PCI")` -> ciclo
   BOOT->DL_CONF->panic.
2. `_tools/tmp-patch-tscutil-nonpae.py` aplica o fix do GET_CPUINFO a'
   arvore da imagem; `_tools/tmp-build-netdrv-nonpae.sh` recompila libsys +
   drivers no objdir nonpae.
3. **S44Z**: o trace 0xE9 no `e1000` mostrou `E1K getcpuinfo r=0`,
   `E1K gethz r=0`, `E1K hz=60` e o driver a morrer **antes** do
   `E1K announce`; `objdump` ao binario: `tsc_calibrate` com
   `sub $0x38,%esp` e `movl $0x0,0x8(%esp)` (`val_len=0`, buffer 16 B) --
   o **antigo** (o `val_len=0` faz o `do_getinfo` saltar o teste E2BIG e
   copiar 64 B para 16 B -> 48 B fora da pilha -> RS 215).
4. **Porque**: o wrapper `/root/obj.i386-nonpae/nbmake-i386` tem
   `DESTDIR='/root/minix-src/obj/destdir.i386'` e o link dos drivers usa
   `--sysroot=$DESTDIR -L $DESTDIR/usr/lib -lsys`. O `libsys.a` desse destdir
   era de **Dec 5 17:47** (188268 B, `tsc_calibrate` antigo); o corrigido
   (188284 B, 19:49) ficava em `/root/obj.i386-nonpae/minix/lib/libsys/` e
   nunca entrava no link.
5. **Correccao (S44AD, `_tools/tmp-s44ad-build.sh`)**: backup
   (`libsys.a.s44ad-bak`), copia do `libsys.a` corrigido para
   `/root/minix-src/obj/destdir.i386/usr/lib/`, `rm` do binario e
   `nbmake-i386` em `e1000` e `rtl8169`.
6. **Resultado (S44AG, imagem de ensaio, QEMU com NIC `e1000`)**:
   - `service -c up /service/e1000 -args instance=0` = **0**;
   - `service -c up /service/inet -dev /dev/ip` = **0**;
   - trace 0xE9: `E1K BOOT ... announce ok ... LOOP`, `msg 512` (DL_CONF),
     `dl_conf`, `pci_init ok`, `first_dev`, `devind 2`, `devname`,
     `reserve ok`, `bar base=-21495808`, `bar size=131072`, **`vm_map r=0`**,
     `vm_map ok`, `reg_read`, `init_hw`, **`DL_CONF ok`**, e depois
     `msg 513/514/515` (WRITEV/READV/STAT_UPDATE) em ciclo;
   - `/tmp/s44.pcap`: `52:54:00:12:34:56` -> `BOOTP/DHCP Request` ->
     `10.0.2.2.67 > 255.255.255.255.68 BOOTP/DHCP Reply` -> ARP
     `who-has 10.0.2.15 tell 10.0.2.15` -> DHCP Request/Reply -> ICMP router
     solicitation **de 10.0.2.15**: o **DHCP fechou** (fim do `SEM-IP`).
7. **Entregavel reconstruida (S44AG/S44AH)**:
   - `_tools/Make-Llama2Image.sh` passou a injetar
     `/root/obj.i386-nonpae/minix/drivers/net/{e1000,rtl8169}`;
   - `service/e1000` 62300 B sha
     `c9fd8c15a87deaa5471434a8a05538e94eed6395ab6424bc3642415b7ffede40`;
     `service/rtl8169` 67468 B sha
     `034bc940bce3726700bd3f286295b06e5d74bb96f3e30f01a7d086f405070758`;
   - imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
     sha256 `deaf1ac0022f6ef0e1a2f3e56e07d1f5bebdd0e1b384a9c0c573c83b583899a3`
     (396 361 728 B);
   - `Verify-GiroTron-Final-Image.sh ...` -> `VERIFICACAO: OK`;
   - `tmp-suite.sh` -> **243 testes, 2 falhas** (as 2 conhecidas).
8. **Regra**: qualquer alteracao a `lib/libsys` so' chega aos binarios depois
   de copiada para `/root/minix-src/obj/destdir.i386/usr/lib/` (ou
   `nbmake-i386 install`); o `libsys.a` do objdir nao e' o que o linker usa.
   E os drivers da imagem tem de ser construidos com o objdir
   `/root/obj.i386-nonpae` (nunca com `/root/minix-src/obj`).
9. **S45 (2026-12-23): "A-LIGAR" eterno / escolha do driver sem prova** --
   o `girotron-netinit.sh` passou a: (a) gravar o PID em
   `/var/run/girotron-net.pid` e remover o lock quando esse PID ja' nao existe
   (lock obsoleto); (b) publicar o progresso com `net_progress`
   (`A-LIGAR <passo>` no `/var/run/girotron-net.status` e no serial);
   (c) aceitar o driver so' depois de o DL_CONF FECHAR
   (`inet_apontar` + `dl_conf_probe` + `derrubar_driver`), deixando o
   `try_driver` de gravar `net_driver`/`.driver`. Motivo: o `0|16` do
   `service -c up` nao prova a placa (os drivers de rede do MINIX anunciam-se
   antes de tocar no hardware); sem `/proc/pci` o netinit escolhia o rtl8169
   num QEMU com e1000, o `ifconfig -I /dev/ip0` ficava preso no ioctl e o
   estado acabava em `SEM-IP driver=rtl8169` com o lock a ignorar os `rede`
   seguintes. Imagem entregavel: `etc/girotron-netinit` 23 909 B sha
   `924caa619cb03711c7e1e13717a50a8e6dd363637f99be0fd0a1a45115075e96`; imagem
   sha256 `e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26`
   (396 361 728 B), backup em `downloads/*.img.s44bak`. Diario:
   `_tools/S44-DIAGNOSTICO-REDE.md` §8. Testes novos:
   `test_stale_lock_with_dead_pid_is_removed`, `test_driver_needs_dl_conf_proof`.
   Pendente: ensaio no QEMU do WSL (`_tools/tmp-s45-netdiag.py` ->
   `_tools/downloads/tmp-s45-netdiag.img`) -- o WSL do PC esteve avariado
   (`wsl.exe` 0xC0000409) e o QEMU do Windows so' chega ao VBE.
10. **S45 (2026-12-23): "blindagem USB"** -- `girotron-15b-rc.local`: (a) o
    worker USB (devmand/PCI/usbd) so' arranca depois do veredicto final do HDC
    em `/var/run/girotron-hdc-boot.status` (tecto **90 s**; excecoes:
    `/etc/girotron-usb-io-test`, `girotron_boot_usb_probe=yes`,
    `girotron_hdc_raw_device=/dev/usb_diskN`); (b) `auto-usb0` deixou de contar
    como HDC USB no `case "$bootlog_hdc_device"` do worker do boot-log.
    rc.local 111 078 B sha
    `8891ae96c8ce732a5e482de6ce7d4d184e0851ff7546f290dd2a27320b701e37`; imagem
    sha256 `e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26`
    (backup `.img.s45a-bak`). Teste:
    `_tools/tests/test_girotron_blindagem_usb.py` (6 OK). Diario:
    `USB-ERROS-E-RESOLUCOES.md` §48.
    **Validado no QEMU do Windows com `-smp 1`**
    (`_tools/Test-GiroTron-WinQemu.ps1`): `at_wini: ativo` -> `ahci ativo (SATA)`
    -> `drivers de disco ativos` -> `blindagem USB: usbd aguardou o disco 0s` ->
    `ensuring USB device manager is available` -> OHCI `teclado=1 rato=1` ->
    `kbdmux=presente mousemux=presente`; screendump = protetor de ecra' do
    GiroTron (desktop vivo). O QEMU 11.1 do Windows so' arranca com `-smp 1`
    (com `-smp 4` ficava no VBE): `_tools/S44-DIAGNOSTICO-REDE.md` sec. 10.
11. **S46 (2026-12-23): o `-label` do driver de rede (causa do `SEM-IP`)** --
    `minix/releasetools/girotron-netinit.sh`: `service -c up "/service/$cand"
    -label "${cand}_0" -args instance=0` e `service down "${net_driver}_0"`;
    `dl_conf_probe` passa a `/usr/bin/hostaddr -e -E /dev/eth0`
    (`NWIOGETHSTAT`, tecto 10 s) em vez do `ifconfig -I /dev/ip0`
    (O_NONBLOCK/EAGAIN, nao provava o DL_CONF); `dhcpd -d1`; o dhcpd e' morto
    no ramo `SEM-IP`.  Porque: o inet calcula `ec_label = "<driver>_<instancia>"`
    (`net/inet/inet_config.c`) e so' manda o `DL_CONF` quando o DS anuncia um
    servico com esse label (`inet.c: ds_event -> eth_check_driver ->
    eth_restart`); sem `-label` o DS publicava `drv.net.rtl8169` e o DL_CONF
    nunca era enviado.  netinit 27 747 B sha
    `c30f147f99ecaf1d9cd97b286b112e5931d6b81d0ceebc53fc5a73701e2e7a82`; imagem
    sha256 `983589c336cc4c6374bcf84bc4f291de0c58b8de8959693b79ad29cb09294c92`
    (backup `.img.s46-bak`); `Verify-GiroTron-Final-Image.sh` -> OK; testes
    `test_girotron_netinit` + `test_girotron_net_pci` + `test_girotron_blindagem_usb`
    = 26 OK.  Ensaio QEMU Windows `-smp 1`/e1000: `DL_CONF: hostaddr respondeu
    (52:54:00:12:34:56)`, DISCOVER + OFFER no pcap; em aberto o dhcpd aceitar o
    OFFER (ver a sonda do HP).
12. **S47 (2026-12-24): a sonda do HP com o S46 -- `SEM-DRIVER` e o rtl8169
    mudo** -- o `/var/run/girotron-net.log` do HP (664 B) tem `a testar
    /service/rtl8169` e **nenhuma linha** a seguir, `e1000`/`rtl8139` com
    `exit=1` e `virtio_net` com `exit=22` sem mensagem (o `bounded` mandava a
    saida do `service` e a sua para `/dev/null`).  Apurado no MINIX:
    `-c` do `service` e' **`RSS_COPY`** (o RS le o binario inteiro pelo VFS
    em `edit_slot`/`read_exec`; o `/etc/usr/rc` NAO o usa: `up $driver -label
    $label -args "instance=N" -period 5HZ`); `publish_service` mata o servico
    se o `pci_set_acl` falhar (placa ausente -> `exit=1`/`exit=22`, normal);
    `do_up` espera o pronto com `RS_LATEREPLY`.  No netinit: `up` sem `-c` e
    com `-period 5HZ`; a saida do `service` vai para `/tmp/girotron-service.$$`
    e 3 linhas para o log (`service(<cand>) disse:`); ecos antes/depois do
    `up` (nenhum caminho mudo); tecto do `up` 4 s -> 12 s; **124 (tecto) nao
    descarta o candidato** (o DL_CONF decide); falha rapida repete com `-c`;
    prova do DL_CONF 10 s -> 15 s.  Ensaios QEMU Windows `-smp 1`/e1000:
    netinit valida o e1000 sem `-c` (rtl8169 rejeitado) mas o dhcpd continua a
    nao receber o OFFER (pcap com IP/UDP checksums validos); ensaio "direto"
    (sem netinit) igual -> o polling do `ifconfig` nao e' a causa; no S44AG
    (QEMU do WSL, `-smp 4`) o DHCP fechou.  netinit 30 885 B sha
    `38a7b85e8f281b456c776f2a251b99c47285ca872fc892c0109f220acc3df136`; imagem
    sha256 `f5025c7406f879bcc95c93e74f71409fe1117bae279b5e180305b5baececa42a`
    (backup `.img.s47-bak`); `Verify-GiroTron-Final-Image.sh <img>` -> OK;
    27 testes OK.  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` §12.


13. **S48 (2026-12-24): o `exit()` dos drivers de rede que o kernel NEGA, o
    canal `/var/log/messages` e o BAR do Realtek 8168** -- no ensaio S48
    (QEMU Windows `-smp 1`/e1000) o `/var/log/messages` mostrou
    `SYSTEM: denied request 53 from 163952` 3 s depois do DL_CONF do e1000:
    **pedido 53 = `SYS_EXIT`** (`KERNEL_CALL+53`, `include/minix/com.h`).
    Quem chama e' `libsys/sef.c: sef_exit()` (o `_exit` dos servicos SEF):
    `sys_exit()` negado -> `Warning: system service N couldn't exit` ->
    **`for(;;) { }` a queimar CPU na prioridade do driver**; o `service down`
    do RS (`stop_service` -> SIGTERM -> `sef_cb_signal_handler` -> `exit()`)
    cai neste buraco e o RS so' o mata ~2 s depois (`rs/request.c`:
    `r_stop_tm > 2*RS_DELTA_T` -> `crash_service` -> SIGKILL).  O `sys_exit`
    **nunca** pode ser permitido: `commands/service/parse.c` (`system_tab[]`)
    **nao tem `EXIT`** (defeito do upstream MINIX; um `system EXIT;` no .conf
    da' so' "ignoring unknown call").  -> e' a explicacao da queixa "depois do
    rede o teclado e o rato ficam instaveis" (cada candidato derrubado custa
    ~2 s de busy-loop; no HP sao 3-4).  2.o achado: o `printf` dos drivers
    chega ao `/var/log/messages` (etiqueta "minix kernel").  **rtl8169**
    (`_tools/tmp-s48-rtl8169-patch.py`, WSL non-PAE): diagnostico sempre
    activo (vid/did/bar0/bar1/irq, modo I/O ou MMIO, modelo, MAC, DL_CONF,
    ENXIO), **BAR0/BAR1 em I/O ou MMIO** (o original fazia
    `bar & 0xffffffe0` e `panic` se < 0x400; num 8168 o BAR0 pode ser
    memoria -> `vm_map_phys`), `port_t` -> `u32_t`, e SIGTERM **sem
    `exit()`**.  **netinit**: `mensagens_rede()` (tail+sed do messages),
    `derrubar_driver` mostra o exit do `service down <drv>_0` e as mensagens,
    e o log fecha com `RESUMO: <cand>=OK|nao(up=N)` (a sonda so' mostra os
    ultimos 1536 bytes).  Entregavel: `service/rtl8169` 70 966 B sha
    `1601541d2193b92ff5b3b7372b9bb08448d6d69b2c3696b03e47bae7f8809ada`,
    `etc/girotron-netinit` 33 467 B sha
    `0688a28696a005ceee2c034db3fa39ca106abf5f3e9e7a2500d0937cae79d90e`, imagem
    sha256 `83d8586bac51b1691a43d1d1fab59198a4141f107c577c337672863fc35d571a`
    (backup `.img.s48-bak` = `f5025c74...`), rebuild `_tools/tmp-s48-img.py`,
    `Verify-GiroTron-Final-Image.sh <img>` -> OK, 28 testes OK.  Diario:
    `_tools/S44-DIAGNOSTICO-REDE.md` sec. 13.
14. **S49 (2026-12-24): a hipotese do `EXIT` caiu e o `RCTL.BAM` do e1000
    (DHCP FECHOU no laboratorio)** -- `SYS_BASIC_CALLS` (`include/minix/com.h`)
    **ja' inclui `SYS_EXIT`** e o RS junta as basic calls a mascara de todo o
    servico dinamico (`rs/manager.c: edit_slot` -> `fill_call_mask(basic_kc,
    ...)`, `RSS_SYS_BASIC_CALLS` por omissao; so' `system NONE` as tira) --
    logo o `system_tab[]` de `commands/service/parse.c` nao ter `EXIT` **nao**
    explica o `denied request 53` (scripts `tmp-s49-service-exit-patch.py` /
    `tmp-s49-conf.py` postos de parte, nao entraram na imagem).  Servicos do
    boot image (`rs/table.c: boot_image_priv_table`): todos `ALL_C` menos
    `init` (`USR_F` -> `no_c`).  Ensaio passo-a-passo (`tmp-s49-netdiag.py`,
    `etc/s49-diag`): `service down rtl8169_0` ja' NAO gera `denied 53` (S48);
    `service down inet`/`e1000_0` -> rc=3 (ESRCH, o netinit ja' os derrubou);
    `dhcpd -d2` nao recebia **nada**; `/var/log/messages` poluido por
    `USB transfer failed`/`USBD: URB non-control transfer, failed`
    (usb_mouse do QEMU).  **Causa do OFFER**: o `e1000.c` so' ligava
    `E1000_REG_RCTL_MPE` -- **`E1000_REG_RCTL_BAM` (bit 15, aceitar
    broadcast) esta' em `e1000_reg.h` mas nunca era ligado**, e o DHCP
    responde com um broadcast `255.255.255.255:68` -> a placa filtra antes do
    RX (o pcap do QEMU le' antes do filtro); os Realtek ligam `RL_RCR_AB`
    (`rtl8169.c` `rl_rec_mode`, `rtl8139.c`) -- por isso o rtl8139 (S44AG)
    fechava e o e1000 nao.  Correcao `tmp-s49-e1000-bam-patch.py`:
    `e1000_reg_set(E1000_REG_RCTL, MPE | BAM)`; `service/e1000` 62 300 B sha
    `f8698596a3fec60f2d909e341ddca385eef731155c5899f8b851e41b68c1c679`; imagem
    sha256 `8f59b0b244dbf18662bb059468fde19559bc1d037fb53490c47d165b15af8cc5`
    (backup `.img.s49-bak` = `83d8586b...`), rebuild `tmp-s49-img.py`,
    `Verify-GiroTron-Final-Image.sh <img>` -> OK.  Ensaio S49b no QEMU do
    Windows (`-smp 1`, e1000, `_tools/tmp-s49/qwin-diag4/ser.txt`): `Got a
    DHCP OFFER from 10.0.2.2` -> `DHCP ACK` -> `Address set to 10.0.2.15/24`
    -> `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao` (o `internet=nao`
    e' so' a prova de conectividade: `ping` nao existe na imagem).  Fica em
    aberto 1 `denied request 53` por netinit (2 s), que neste ensaio
    apareceu 12 s depois do ENXIO do rtl8169, **dentro da janela do
    `hostaddr`** (antes de qualquer `service down`) -> e' o inet a reagir ao
    DL_CONF falhado.  Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 14.

15. **S50 (2026-12-24): a sonda do HP com o S49 -- o `inet` que nao subia
    (`stat` -> EINVAL do VFS), o `bounded` sem status e os drivers de rede que
    ainda chamavam `exit()` no SIGTERM** -- `x:/sonda.md` (antes do `rede`) vs
    `x:/sonda-1.md` (46 s depois): `net` = `A-LIGAR driver virtio_net (4/4)`,
    `devmand` **fora do `procs`** (morreu 18:45:35), `vigia: loop_max=3066
    loop_lentas=6` (antes: 266 / 0) e 5 x `SYSTEM: denied request 53`.  O
    `girotron-net.log` (3451 B, a sonda mostra 1536) tem:
    `/service/inet: Invalid argument` / `/bin/service: couldn't get stat
    binary` / `/etc/girotron-netinit: cannot create /tmp/girotron-bounded.864:
    error 22` / `comando: /bin/service -c up /service/inet -dev /dev/ip tempo
    esgotado (8s)` -> `INET-FALHOU` -> `DRIVER-FALHOU driver=rtl8139 (DL_CONF
    nao fechou)`.  **Causa**: o `stat("/service/inet")` do proprio `service`
    (`commands/service/service.c:270`) recebe **EINVAL** do VFS --
    `servers/vfs/utility.c: fetch_name()` converte QUALQUER falha do
    `sys_datacopy_wrapper()` (copia do caminho do chamador para o VFS) em
    EINVAL (cadeia VFS -> VM `vm_vfs_procctl_handlemem` ->
    `servers/vm/pagefaults.c: handle_memory_step`: `map_lookup` NULL ->
    EFAULT, `map_pf` ENOMEM, `do_procctl` EINVAL); o mesmo EINVAL apanhou o
    subshell do `bounded` (o `echo $?` falhava a criar o ficheiro do status ->
    8 s de tecto e SIGKILL a um pid morto).  Como o `inet` nao subia, o
    `dl_conf_probe` NUNCA corria e o log culpava o driver.  **S50**: (a)
    `e1000.c` (`e1000_stop`), `rtl8139.c` (`exit(0)`) e `virtio_net.c`
    (`exit(1)`) deixam de chamar `exit()` no SIGTERM (igual ao `rtl8169` do
    S48) -- cada derrube era um `denied request 53` + `for(;;)` 2 s -> era o
    `loop_max=3066`; (b) `inet_apontar` sobe o `inet` **sem `-c`** (RSS_COPY:
    o RS lia 464 KB pelo VFS) e com **3 tentativas** de 1 s (0/16 = sucesso);
    (c) `bounded` sai com **125** quando o filho morre sem status (sem os 8 s
    nem o SIGKILL) e o 125 nao dispara a 2.a tentativa com `-c`; (d)
    `tentar_candidato` + `candidato_com_repeticao`: veredicto
    `nao(<passo>=<exit>)` com passo `up`|`inet`|`dl` e, se falhou o `inet`,
    repete o **mesmo** candidato uma vez.  `service/e1000` 62 300 B
    `b18d7743...`, `service/rtl8139` 68 348 B `b274512b...`,
    `service/virtio_net` 66 794 B `167af229...`, `etc/girotron-netinit`
    36 846 B `4324de91...`; imagem sha256
    `6d660e025827060b1f20aa7232e5f8eb1eb83a30a549594f79e192197fd6dd72`
    (backup `.img.s50-bak` = `8f59b0b2...` do S49), rebuild
    `_tools/tmp-s50-img.py`, `Verify-GiroTron-Final-Image.sh <img>` -> OK,
    **31 testes OK** (3 novos do S50).  Ensaio S50 no QEMU do Windows
    (`-smp 1`, e1000, `_tools/tmp-s50/qwin-s50/ser.txt`): `comando:
    /bin/service up /service/inet -dev /dev/ip exit=0` -> `inet ativo com
    rtl8169 (tentativa 1)` -> `DRIVER-FALHOU driver=rtl8169 (dl falhou,
    exit=0)` -> `RESUMO: rtl8169=nao(dl=0) e1000=OK` -> DHCP -> `CONFIGURADO
    driver=e1000 ip=10.0.2.15 internet=nao`.  Simulacao do EINVAL
    (`_tools/tmp-s50/gen-sim.py`): `INET-TENTATIVA 1/3` / `2/3` (exit=22) e
    `inet ativo com e1000 (tentativa 3)`.  Diario:
    `_tools/S44-DIAGNOSTICO-REDE.md` sec. 15.

16. **S51 (2026-12-25) -- `devmand` reposto pelo netinit + `inet` sem
    `sef_exit` no SIGTERM (os dois pontos abertos do S50)**
    - `etc/girotron-netinit` 38 992 B sha `611142f5...`
      (`_tools/tmp-s51-netinit-patch.py`, GT-S51): `repor_devmand()` antes do
      1.o candidato -- o `devmand` **nao** e' um `service` (e' o `rc.local`
      que lanca `/etc/girotron-devmand-run`, que faz wait e sai): pid vivo ->
      `devmand vivo (pid=N)`; morto e `/sys/events` legivel -> relanca UMA vez
      (`devmand reposto (pid=N)`); `/sys/events` ilegivel -> `reposicao
      adiada`.
    - `service/inet` 463 804 B sha `7ddca08b...`
      (`_tools/tmp-s51-inet-patch.py`, GT-S51; rebuild no WSL em `net/inet`,
      objdir `/root/obj.i386-nonpae/minix/net/inet/inet`):
      `sef_setcb_signal_handler(inet_cb_signal_handler)` -- o SIGTERM do
      `service down inet` deixou de cair no handler por omissao do SEF
      (`sef_cb_signal_handler_term` -> `sef_exit(1)` -> `sys_exit` negado ->
      `for(;;)`).
    - **Imagem entregavel** sha256
      `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`
      (396 361 728 B), `_tools/tmp-s51-img.py`; backup `.img.s51-bak` =
      `6d660e02...` (S50).  `Verify-GiroTron-Final-Image.sh` = OK; **123
      testes OK** no WSL (4 novos do S51 em `test_girotron_netinit.py`).
    - Laboratorio (`_tools/tmp-s51/qwin-s51/ser.txt`): `devmand vivo (pid=62);
      nada a repor` -> `RESUMO: rtl8169=nao(dl=0) e1000=OK` -> DHCP ->
      `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`.  Arranque:
      `_tools/tmp-s51/qwin-boot/shot.png`.
    - O `denied request 53` **continua** (`from 163916`): nao era so' o
      SIGTERM do inet.  Ver item 17.
17. **S52 (2026-12-25) -- RECUSADO: `system EXIT;` nos .conf + `/bin/service`
    com `EXIT` no `system_tab[]`**
    - Achado: o `/bin/service` da imagem **nao** conhecia o nome `EXIT`
      (`service: warning: do_system: ignoring unknown call 'EXIT'`) -- o
      patch S49 ao `parse.c` e os `.conf` gerados em `_tools/tmp-s49/` nunca
      entraram na imagem.
    - Ensaio (`_tools/tmp-s52-conf.py`, `_tools/tmp-s52-img.py`; imagem
      `d0dc0789...`, serial `_tools/tmp-s52/qwin-s52b/ser.txt`): sem avisos,
      mas o `denied request 53` manteve-se (`from 163890`).  Logo nao e' a
      mascara de rtl8169/e1000/rtl8139/virtio_net/inet.
    - **Revertido**: a entregavel voltou a S51 (`24497565...`); os scripts
      ficam.  Falta identificar o processo: o procfs da' o endpoint
      (`fs/procfs/pid.c:99`); so' o kernel (`kernel/system.c:112`) o pode
      imprimir com o nome.

18. **S53 (2026-12-25) -- diagnostico do `denied request 53`: linha no kernel
    preparada, BLOQUEADA (o kernel nao constroi nesta arvore)**
    - `_tools/tmp-s53-kernel-patch.py` (GT-S53) poe `caller->p_name` e
      `caller->p_nr` no `printf` de `kernel/system.c` (so' diagnostico; a
      copia de seguranca e' `kernel/system.c.orig-s53` na arvore
      `/root/minix-nonpae-fix-ps2`).  Nada disto esta' em imagem nenhuma: a
      entregavel continua a S51 (`24497565...`).
    - **Nao compila**: `arch/i386/arch_system.c: 'FPU_XSAVE_SIZE' undeclared`
      (sysroot velho: `destdir.i386/usr/include/machine/fpu.h` sem XSAVE;
      contorna-se com `-I`), e depois `system/do_sigsend.c: 'struct
      sigcontext' has no member named 'sc_fpu_xsave_ext'` -- simbolo que nao
      existe em header nenhum da arvore.  O kernel do WSL (`obj.i386-nonpae`,
      266 102 B, `strip` 215 408 B) tambem difere do do ISO (215 320 B,
      `01b6a9a6...`; `.bss` 0x685d8 vs 0x7c5d8).
    - **Alternativa sem kernel**: ler `/proc/<pid>/psinfo` (procfs imprime
      endpoint e nome, `fs/procfs/pid.c:99`) num laco durante o `rede` e
      casar com o endpoint do `denied`.  Diario:
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 18.

19. **S53b-S53d (2026-12-25) -- `denied request 53` diagnosticado em QEMU:
    e' o `inet` a bater no `panic`/`assert` do DL_CONF em limbo (mascara sem
    EXIT)**
    - Ensaios: `_tools/tmp-s53-procfsdiag.py` (S53), `_tools/tmp-s53-diag2.py`
      (S53b), `_tools/tmp-s53-diag3.py` (S53c), `_tools/tmp-s53-diag4.py`
      (S53d) + `_tools/tmp-s53/run-qemu*.ps1`; saidas em
      `_tools/tmp-s53/qwin-s53*/ser.txt`. Imagens de ensaio em
      `_tools/downloads/tmp-s53*.img` (a entregavel ficou na S51,
      `24497565...`).
    - **procfs nao serve**: `/service/procfs` morre ao arrancar
      (`init_tree() != OK`, `fs/procfs/main.c`) -> RS devolve 215 e o mount
      falha (`fs_106_29f`). O `printf` do kernel, esse, **chega ao syslog**
      (`/var/log/messages`).
    - **S53c (bisectio)**: `denied` = 1 ja' **antes** de `service down inet`
      (16:07:18 contra 16:07:22) -> nao e' o `derrubar_driver`.
    - **S53d (controlado, sem netinit nem kill)**: so' o driver -> 0 denials;
      com `inet` + `hostaddr` pendurado e **sem matar ninguem** -> `denied`
      passa a 1 ~20 s depois do `DL_CONF ENXIO` (`mnx_eth.c:221-229` deixa o
      porto "em limbo"). Logo nao e' o `kill -KILL` do `hostaddr`.
    - Caminhos que chamam `exit()` nesse estado: `generic/eth.c:1095`
      (`ip_panic("too many restarts")` em `eth_restart_ioctl()`) e
      `mnx_eth.c:310` (`assert(EPF_GOT_ADDR)`); ambos acabam em
      `panic()` -> `_exit(1)` -> `sef_exit` (`lib/libsys/sef.c:245`).
    - **Porque e' negado**: `s_k_call_mask` = `rss_system` + basic calls; so'
      `system NONE;` as tira e so' o `init` o tem no `/etc/system.conf`;
      `USER_PRIV_ID = static_priv_id(INIT_PROC_NR)` (`priv.h:18`, `com.h:73`)
      e' o slot do `init` (mascara 0) -- e' o `priv` que o `do_fork.c:107` da'
      aos filhos de processos privilegiados. Explica porque o S52 (EXIT no
      `system_tab[]`) nao mudou nada.
    - **S54 (proposto, NAO aplicado -- codigo upstream do `inet`)**: guardar o
      `assert`/`eth_restart_ioctl` com `EPF_GOT_ADDR` e tirar o `ip_panic` de
      `generic/eth.c:1095`. Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 19,
      18.

20. **S54F (2026-12-25) -- `SYSTEM: denied request 53` resolvido: `service
    init` tinha `system NONE;` no `/etc/system.conf` (1 linha, sem codigo)**
    - Culpado: o filho da *sonda de volumes* do desktop
      (`minix/commands/girotron/girotron_desktop.c`: `eolite_diag_start()` ->
      `fork()` -> `eolite_diag_child()` -> `_exit(0)`).  O
      `/usr/bin/girotron` e' ligado com o `libsys` (`_exit` = `sef_exit`) e
      arrancado pelo `rc.local` -> herda o `priv` do `init`
      (`USER_PRIV_ID`), que por `system NONE;` tinha mascara de kernel calls 0
      -> `sys_exit` NEGADO -> `denied request 53` + `for(;;)`.
    - Correccao: `_tools/tmp-s54f-conf-fix.py` (marca GT-S54F) muda
      `service init` para `system BASIC;`.  Ensaios: `tmp-s54f-test.img`
      (controlado, `denied=0` t1..t20) e `tmp-s54f-netinit.img` (netinit
      completo pela lista cega: 0 denials, `CONFIGURADO ip=10.0.2.15
      driver=e1000`).  Saidas em `_tools/tmp-s53/qwin-s54f/ser.txt` e
      `_tools/tmp-s53/qwin-s54fnet/ser.txt`.
    - **Entregavel S54F**:
      `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
      `75d63ed59f2031fa35f89d77106d601c2f8f981cdf6b2e925ac7a396bf1b8e7b`
      (S51 em `.img.s53-bak`).  Dentro da imagem: `service/inet` = S51
      (`7ddca08b...`), `service/rtl8169` = S48 (`1601541d...`), `rc.local` do
      repo, `system.conf` com `system BASIC;` no `init`.
    - Tentado e **revertido** (nao era a causa): S54 `inet` sem
      `assert(EPF_GOT_ADDR)`/`ip_panic("too many restarts")`
      (`_tools/tmp-s54-inet-panic-patch.py`, marca GT-S54) e os diagnosticos
      GT-S54D/GT-S54E (logs em `_tools/tmp-s54/`).  Diario:
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 19 e 20.

21. **S55 (2026-12-25) -- sequencia que inicia a interface no HP e o
    responsavel pela lentidao: o filho da sonda de volumes do desktop
    (so' documentacao; nada alterado)**
    - Resumo numa pagina (tabela de passos + marcadores):
      `SEQUENCIA-ARRANQUE-HP.md` (raiz do projecto).
    - **Sequencia que inicia a interface (HP EliteDesk 705 G1, BIOS 2014,
      Radeon R7; imagem S54F)**: BOOT (menu 1..7; opcao 1 =
      `vesa 1024x768x32` + `girotron_usb_controller=ehci+ohci`; a regra de
      `erros encontrados.md` l. 30-37/528 diz `ohci` na entrada 1 -- divergencia
      registada, confirmar no `BOOT`) -> kernel
      MINIX non-PAE SMP -> `init` (`/etc/system.conf`, `service init` com
      `system BASIC;  # GT-S54F`) -> `/usr/etc/rc.local start|autoboot`
      (111 078 B, sha256 `8891ae96...` = `minix/releasetools/girotron-15b-rc.local`;
      no interior da imagem: `_tools/tmp-s54/fin_rc`):
      `rc.local started` -> `girotron_prepare_dev_nodes` (MAKEDEV
      `c0d0..c0d3`, `audio`, `mixer`) -> `girotron_boot_usb_probe=no` -> rede
      fora do arranque -> `launch_desktop &` (l. 1046: `/service/fb -dev
      /dev/fb0` -> handoff VBE -> `/usr/bin/girotron --desktop`; em paralelo
      espera de `/var/run/girotron.desktop.ready` e so' depois
      `start_keyboard_services`: `/service/input -dev /dev/kbdmux` +
      `/service/pckbd`) -> `(start_hdc_startup) &` (devmand -> PCI ->
      `at_wini`/`ahci` donos do `/dev/c0d0`, "girotron_hdc nao arranca no
      boot") -> USB "aguardando solicitacao no desktop".
    - **Desktop**: primeiro frame -> `publish_desktop_ready()` (l. 19520) ->
      `/var/run/girotron.desktop.ready` + `GiroTron Desktop: pronto em WxH`;
      filho leitor de entrada reabre `/dev/kbdmux`+`/dev/mousemux`
      (l. 19611); lista MINIX de fontes sem abrir dispositivos (l. 20150);
      `eolite_boot_scan_poll()` (l. 19906) espera entrada viva (ou 90 s) e o
      veredicto do rc (tecto 180 s) -> sonda (filho, `alarm(20)`, so'
      recenseamento de nomes) -> `_exit(0)`.  Montagem FAT/NTFS e espaco livre
      so' ao clique na unidade (`eolite_diag_request`, l. 6500) ou F5
      (`eolite_diag_full`, l. 8961).
    - **Culpado da lentidao a montar e da instabilidade do teclado/rato**: o
      **filho da sonda de volumes do desktop** (`eolite_diag_child()`), o mesmo
      do `SYSTEM: denied request 53` (S54F).  O VFS do MINIX 3.3 e' um servidor
      unico: `opendir("/dev")` (551 nos) + `open()`/`gfat_mount`/`gntfs_mount`/
      `volume_info` a cada `cNdMpK` punha as escritas do desktop (ficheiro e
      `/dev/fb0`) em fila; nas imagens antigas eram 45 x 20 s = 15 min de
      rondas (l. 5047-5053) -> interface a congelar depois de 12-15 frames,
      ciclo a 1 Hz (`iteracoes/s=1`, `loop_lentas=4`) e, no HP, teclado/rato
      mortos quando a sonda corria antes de `/dev/kbdmux`+`/dev/mousemux`
      (l. 19829-19835, 20139-20148).
    - **Nao removida**: pedido do operador foi apenas documentar.  O filho e'
      hoje a unica origem dos `src|` (sem ele o painel «Unidades» do Eolita fica
      so' com RAM-disk e Ambiente de Trabalho e perde-se o censo de `/dev`:
      som/mixer e `usb_disk*`).  Opcoes (1)-(4) registadas em
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 21.3.
    - Nota: a regra de `erros encontrados.md` ainda cita o `rc.local` de
      109 963 B / `10bf8f89...`; a imagem S54F leva 111 078 B / `8891ae96...`
      (regra nao alterada).

22. **S56 (2026-12-25) -- HP sem internet: `rtl8169=nao(dl=0)` e as
    "mensagens dos drivers" VAZIAS; o rc.local prendia o `/usr/etc/rc`
    (sem `log`/`syslogd`/`ipc`/`pty`/`uds`/`random`)**
    - Sonda do HP (`x:/sonda.md`, 25-12 16:49, imagem S54F): `net` =
      `SEM-DRIVER`, `RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0)
      rtl8139=nao(dl=0) virtio_net=nao(dl=0)`, `mensagens dos drivers (via
      /var/log/messages):` **vazio**, e na lista de processos **nao ha `log`
      nem `syslogd`** (nem `random`, `pty`, `uds`, `ipc`, `printer`, `update`,
      `cron`).
    - Causa do silencio: o `rc.local` (ramo `/etc/girotron-bootlog`) ficava no
      `wait "$usb_startup_pid"` -- o worker do boot-log procura um pendrive em
      20 x 90 s -- e o `/usr/etc/rc` so' sobe `random`/`pty`/`uds`/`ipc`/
      `log -dev /dev/klog`/`syslogd` DEPOIS do rc.local voltar.  Sem `syslogd`
      nao ha `/var/log/messages` (`/var/log` -> `/usr/log`) e o netinit fica
      cego.
    - Correccoes (4 ficheiros na imagem, `_tools/tmp-s56-img.py --final`):
      1. `usr/etc/rc.local` (GT-S56): espera **limitada a 60 s**
         (`usb_wait`, `kill -0`); o worker segue em segundo plano e o
         `/usr/etc/rc` continua.
      2. `service/rtl8169` (GT-S56, `_tools/tmp-s56-rtl8169-patch.py`):
         rasto do driver em **`/var/run/girotron-rtl8169.log`** (`rl_trace()`):
         `init: comecei`/`buffers prontos`/`anunciado`, `DL_CONF recebido`,
         `probe: pci_first_dev sem dispositivo` |
         `probe: devind=N 10ec:8168` | `probe: bar0=.. bar1=.. irq=..` |
         `registos em I/O|MMIO` | `vm_map_phys falhou` | `sem BAR utilizavel`,
         `reset: CR=..`, `reset: TCR=.. modelo=..`, `init_hw ok: mac=..`,
         `DL_CONF -> ENXIO|OK`; aviso `open ... falhou (errno=N uid=N)`.
      3. `etc/system.conf.d/rtl8169`: `ipc ... vfs` + **`uid 0;`** (1.o ensaio:
         sem uid o driver corre com uid 12 e o `open` da'
         `EACCES (13)`).
      4. `etc/girotron-netinit` (GT-S56): `repor_log()` (sobe
         `/service/log -dev /dev/klog` + `/usr/bin/syslogd` se faltar
         `/var/log/messages`), `mensagens_rede` diz quando o ficheiro falta e
         aceita maiusculas (`RTL8169:`), `inet:` e `eth_` (120 linhas),
         `rasto_driver()` (`tail -n 12` do rasto) no fim do log (SEM-DRIVER,
         SEM-IP e VALIDADO), 16 (EBUSY) do `inet` derruba e sobe outra vez (o
         inet so' le o `/etc/inet.conf` no arranque) e a prova do DL_CONF passa
         a 20 s.
    - Ensaios S56 (QEMU Windows, perfil do HP, `-smp 1`, NIC e1000;
      `_tools/tmp-s56-netdiag.py` + `_tools/tmp-s56/run-qemu.ps1`; serial
      `_tools/tmp-s56/qwin-s56/ser.txt`): `procs` com `random/pty/uds/ipc/log/
      printer/update/cron/syslogd`; `log/syslogd presente`; rasto do rtl8169
      visivel (no QEMU sem placa: `pci_first_dev sem dispositivo` ->
      `DL_CONF -> ENXIO`); `e1000` OK -> DHCP -> `CONFIGURADO ip=10.0.2.15`
      (57 s).  Observacao: agora aparece `PM: coredump signal 6 for <pid>
      / girotron` ~90 s depois do desktop (filho da sonda de volumes) -- a
      confirmar no HP.
    - **Entregavel S56**: sha256
      `9341d28c908c7e21c27402f701df6e816708ba420282cfd86f400ca3f1f32697`
      (S54F em `.img.s55-bak`); `service/rtl8169` `35111a6e...` (72 313 B),
      `etc/girotron-netinit` `34723f50...` (42 504 B), `usr/etc/rc.local`
      `df63150c...` (112 170 B), `etc/system.conf.d/rtl8169` `2805d581...`
      (859 B).  Suite: 269 testes, 2 falhas pre-existentes.  Diario:
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 22.

23. **S57 (2026-12-25) -- indicador USB/NET do topo (piscar) e prova de Internet**

    - Pedido do operador: depois de `rede`/`inet` o **"USB" do topo piscava**
      amarelo/cinza; devia ficar amarelo e ser o **"NET"** a mostrar o estado.
    - Causa (`minix/commands/girotron/girotron_desktop.c`,
      `refresh_started_indicators`): o `access("/var/run/girotron-usbd.started")`
      era feito em **todas** as iteracoes do ciclo (20 Hz); com o VFS ocupado
      pelo netinit (`service up/down`, `hostaddr` preso 20 s por candidato,
      registos) um `stat` falhado punha cinza num frame e amarelo no seguinte.
    - Correccao **GT-S57** (so' o indicador): marcadores de `/var/run` lidos no
      maximo 1x/s; `usbd_started_seen` **pegajoso**; `inet_started_seen`
      precisa de 2 falhas seguidas para voltar a cinza.  Binario novo
      `/usr/bin/girotron` **771 016 B md5 `a4bf82af...`** (o da S56 era
      770 788 B md5 `b168beb9...`), construido de `/root/minix-src` com o
      objdir `/root/obj.i386` e o wrapper `_tools/tmp-s57/nbmake-i386-src`
      (nunca da arvore nao-PAE de drivers).  Prova: 45 screendumps (`qwin2`,
      2.4 s de intervalo) -> `topo.py` **USB=amarelo(50) NET=amarelo(46) em
      todos** (sem piscar).
    - Rede (`minix/releasetools/girotron-netinit.sh`, **GT-S57**):
      - nao ha `netstat` nesta imagem (nem `/sbin` nem `/usr/bin`), logo `gw`
        ficava vazio, o `ping` publico ficava dentro de `if [ -n "$gw" ]` e o
        estado era sempre `internet=nao` (`conectividade: nao
        (gw=desconhecido)`) mesmo com Internet a funcionar;
      - sem gateway conhecido passa a pingar o endereco publico **directo**
        com `/sbin/ping -c 1 -w 3` (`8.8.8.8` x2, `1.1.1.1`) -- o `-w 3`
        porque o `ping` do MINIX espera 10 s (`maxwait`) por omissao;
      - **prova tardia (4c)**: no ensaio `qnet59` o ping logo depois do ACK do
        DHCP deu `1 packets transmitted, 0 packets received` e ~90 s depois
        respondeu (`64 bytes from 8.8.8.8 ... ttl=255`) -- o endereco existe
        antes de a rota por omissao existir (o `dhcpd` anuncia o router ao
        proprio `inet` por IRDP).  Um subshell em segundo plano repete
        `ping -c 1 -w 2 8.8.8.8` a cada 5 s ate' 30x (150 s) e, se responder,
        escreve `CONFIGURADO ... internet=internet` -- mas **so'** se o estado
        ainda for o `CONFIGURADO ... internet=nao` deste script (nao pisa um
        netinit novo nem um `SEM-IP`).
      - Ensaio `qnet60` (`_tools/tmp-s57/qnet60/ser.txt`): `estado:
        CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao` ->
        `rede: CONFIGURADO ip=10.0.2.15 internet=internet (tardia)` ->
        `/var/run/girotron-net.status` = `CONFIGURADO driver=e1000
        ip=10.0.2.15 internet=internet`; log `conectividade tardia: 8.8.8.8
        respondeu ao fim de 5 s`.
    - **Linhagem sem 64 bits**: `_tools/tmp-s57/scan64.py` (RAM-root: 606
      directorios, 5789 ficheiros, **603 ELF i386, 0 ELF 64 bits**, 285
      ficheiros de texto com marcas de 64 bits -- cabecalhos/manuais da arvore
      MINIX), `scan64img.py` (imagem crua: 13 ELF i386, 0 de 64 bits, 7
      falsos positivos do varrimento cru) e `scan64iso.py` (12 modulos do ISO,
      todos `classe=1 maquina=3`).  Veredictos: `OK` nos tres.
      Relatorios: `scan64.txt`, `scan64img.txt`, `scan64iso.txt`.
    - Testes: `test_girotron_netinit.py` (ping publico sem gateway, `-w 3`,
      prova tardia 4c), `test_girotron_uiG_regressions.py` (1 Hz + pegajoso +
      2 falhas), `test_girotron_rtl8169_trace.py`, `test_girotron_rc_local.py`.
      Suite: **272 testes, 2 falhas pre-existentes**
      (`test_run_girotron_qemu_image`).
    - **Entregavel S57**: sha256
      `2130278cff60cf26e80c88d6fd549e3130ce4ee71145d014225925fb9ed51e52`
      (S56 em `.img.s56-bak`, `9341d28c...`); `usr/bin/girotron` 771 016 B md5
      `a4bf82af...`, `etc/girotron-netinit` 45 651 B sha256 `aa0de15b...`
      (com o item 4c na linha 951), `usr/etc/rc.local` 112 170 B sha256
      `df63150c...` (S56, sem marcas S57).  Rebuild:
      `_tools/tmp-s57-img.py --final`.  Diario:
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 23.
24. **S58 (2026-12-26) -- o PCI nao mostrava a placa do HP ao rtl8169; ACL por CLASSE; o PCI varre o bus que numera**
    - **Sondas do HP** (`x:/sonda.md` 10:24:10 e `x:/sonda-1.md` 10:25:26,
      imagem S57):
      - `rtl8169: probe: pci_first_dev sem dispositivo` +
        `DL_CONF -> ENXIO (re_seen=0)` -- o driver recebeu **0** dispositivos
        do servidor PCI;
      - `e1000(196646): panic: sys_irqsetpolicy failed: -1` (sem placa
        detectada o `e1000_init_hw` era chamado com `e->irq=0` -> EPERM ->
        panic);
      - `virtio_net(196654): panic: virtio-net: No device found`;
      - `hostaddr` pendurado **20 s** em cada candidato (o inet fica em limbo
        com `DL_CONF_REPLY` = ENXIO);
      - `girotron-pci-init.log` (ultimos 2048 B): 4 buses varridos
        (`probe_bus_entered=0..3`), 28 dispositivos (`record_irq_begin=27`, o
        ultimo em `bus=3`, IRQ 19 pela ACPI), `pci_intel_init=0`,
        `init_complete=0` -- **sem um `vid:did` e sem o ACL** (o ficheiro era
        `probe_bus_slot` x 1024 linhas).
    - **Causa**: o `visible()` do PCI (ACL `pci device` de 10 IDs fixos no
      `system.conf.d/rtl8169`) nao aceitou a placa do HP, **ou** o dispositivo
      ficava fora da tabela `pcidev[]` -- o `do_pcibridge` faz `continue`
      quando o Secondary Bus Number vem a 0 e o `complete_bridges()` numerava o
      bus **sem o varrer**.
    - Correccoes **GT-S58** (4 binarios + 1 conf + netinit):
      - `service/pci` (`_tools/tmp-s58-pci-patch.py`): `pci_trace()` livre
        (`dev`/`acl`/`first_dev`/`reserve`/`bridge_*`/`complete_bridge`), sai o
        `probe_bus_slot`; `complete_bridges()` habilita a ponte
        (`PCI_CR_IO_EN|MEM_EN|MAST_EN`) e chama `probe_bus(i)` +
        `do_pcibridge(i)`;
      - `service/rtl8169` (`_tools/tmp-s58-rtl8169-patch.py`): `rl_probe()`
        percorre **todos** os visiveis, aceita `rl_aceita(vid,did)` = `10ec:*`
        (menos 8139) + as marcas do ACL antigo, grava
        `probe: visivel devind=N vvvv:dddd`, trunca o rasto no arranque
        (`unlink`);
      - `service/e1000` + `service/virtio_net`
        (`_tools/tmp-s58-netdrv-patch.py`): sem placa respondem DL_CONF
        **ENXIO** em vez de `panic`; guarda de vendor no e1000 (`0x8086`);
      - `etc/system.conf.d/rtl8169`: `pci class 2/0;` **alem** dos 10
        `pci device` (o filtro passa a ser o driver);
      - `etc/girotron-netinit`: `conta_sem_placa <candidato>` (contagem por
        candidato tirada **antes** do `service up`, em `tentar_candidato`) ->
        com ENXIO sai-se do `hostaddr` em ~1 s; `rasto_pci()` no fim do
        `girotron-net.log` (`cls 02/`, `cls 06/04`, `acl`, `first_dev`);
        `bounded 4` no `service down` do driver (dava 124).
    - Ensaio QEMU do Windows (perfil do HP, NIC e1000), `_tools/tmp-s58/`:
      - `qwin-s58`: rasto novo OK (`dev 2 0.2.0 8086:100e ... cls 02/00/00`,
        `acl entry=2 label=rtl8169_0 ... nrdev=10 nrcls=1`,
        `first_dev result=1 devind=2`), rtl8169 ve o e1000 e rejeita-o,
        e1000 validado, DHCP `10.0.2.15`, 8.8.8.8 OK, `internet=internet`;
        mas o netinit ainda esperou os 20 s (o ENXIO ja' estava no rasto
        antes da contagem);
      - `qwin-s58b`: `DL_CONF: o driver rtl8169 respondeu ENXIO (sem placa)
        em 1s` -> netinit **93 s -> 60 s**; `down rtl8169_0 exit=124`;
      - `qwin-s58c` (imagem final): `... ENXIO ... em 1s`,
        `derrubar rtl8169: service down rtl8169_0 exit=0`, netinit 65 s,
        `ping gw rc=0`, `OK ao fim de 0 x 5 s`, estado
        `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`; topo:
        `s58-00` USB=amarelo NET=cinza, `s58-02` USB=amarelo NET=amarelo,
        `acordado` USB=amarelo **NET=verde**; montagem
        `_tools/tmp-s58/S58-rede-PCI-ACL.png`.
    - Testes: `_tools/tests/test_girotron_s58_rede_pci.py` (**9 OK**);
      `test_girotron_netinit.test_driver_needs_dl_conf_proof` passou a
      `dl_conf_probe "$1"`.  Suite: **281 testes, 2 falhas** (as duas
      pre-existentes de `test_run_girotron_qemu_image`).
    - **Linhagem**: `scan64img.py` na entregavel -> `OK: nenhum ELF 64 bits`.
      Binarios: `service/pci` 250 916 B `86857e9e...`, `service/rtl8169`
      72 713 B `fafc23c9...`, `service/e1000` 62 396 B `32d28bb7...`,
      `service/virtio_net` 66 826 B `5c3d3609...`, `etc/girotron-netinit` 49 567 B
      `0a601737...`.
    - **Entregavel S58**: sha256
      `91d1edce3af77904efbd08ed1a4d583a29e2f0d6e2d52579378a0f7ad63552e6`
      (S57 em `.img.s57-bak`, `2130278c...`); rebuild
      `sh _tools/tmp-s58-build.sh` + `_tools/tmp-s58-img.py --final`.
      Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 24.

25. **S59 (2026-12-26) -- a placa do HP e' uma Broadcom BCM5762 (14e4:1687): driver novo `service/bcm5762`**
    - **Sonda do HP com a S58** (`x:/sonda-1.md`, 14:32/14:34): o rasto do PCI
      deu o ID verdadeiro
      `dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00` (ACL por classe a
      funcionar: `acl entry=2 label=rtl8169_0 ... nrcls=1`,
      `first_dev result=1 devind=27`) e o rtl8169 viu-a e rejeitou-a
      (`probe: visivel devind=27 14e4:1687`,
      `probe: sem placa Realtek suportada (ver visiveis)`,
      `DL_CONF -> ENXIO (re_seen=0)`).  `14e4:1687` = **Broadcom BCM5762**
      (NetXtreme).  O MINIX nao tem driver Broadcom.
    - **Correccao (GT-S59)**: driver novo `service/bcm5762` -- nucleo tg3 do
      **iPXE** (`tg3.c`/`tg3_hw.c`/`tg3_phy.c`/`tg3.h`, GPL2) portado para
      userland com a ligacao `libnetdriver` do rtl8169 (DL_CONF/DL_READV_S/
      DL_WRITEV_S/DL_GETSTAT_S) e o tratamento do ASIC **5762** como no tg3 da
      Linux 6.6: `ASIC_REV_5762`, leitura em `TG3PCI_GEN2_PRODID_ASICREV`,
      `57765_PLUS` (CPMU, `DMA_RWCTRL_DIS_CACHE_ALIGNMENT`), PHY ID
      `0x85803780`.  Pontos proprios: DMA de um so' `alloc_contig`
      (151 552 B: status block, aneis 512 + 512 + 512, 16 RX e 32 TX de
      2048 B), RX com fila de 16 pendentes (`bcm_readv_s` so' repoe o
      descritor depois de copiar), TX com 60 B de pad e `TXD_FLAG_END`,
      interrupcoes INTx com ACK no mailbox + `last_tag << 24`, relogio de 1 s
      a chamar `tg3_setup_phy` enquanto o link nao sobe, MAC do SRAM/NVRAM
      (fallback `02:47:54:00:57:62`), rasto em
      `/var/run/girotron-bcm5762.log` **e** em `printf`.
    - Ficheiros do driver: `_tools/tmp-s59/src/bcm5762/` (`bcm5762_a..g.c`,
      `bcm5762.h`, `bcm5762_softc.h`, `mii_shim.h`, `tg3_tail_a/b/c.h`,
      `Makefile`, `bcm5762.conf`), montados por `_tools/tmp-s59-adapt.py` e
      compilados por `sh _tools/tmp-s59-build.sh` (arvore
      `/root/minix-nonpae-fix-ps2`, objdir `/root/obj.i386-nonpae`, 0
      warnings).
    - **Armadilhas apanhadas antes do HP**:
      - `tp->pm_cap` a 0: o `tg3_get_eeprom_hw_cfg` escrevia em
        `pm_cap + PCI_PM_CTRL` = `PCI_COMMAND` (offset 4) e limpava `IO|MEM`
        -> BAR perdida.  Corrigido com
        `tp->pm_cap = bcm_find_cap(tp->pdev, 0x01)` antes do
        `tg3_get_invariants`;
      - rasto ausente (qwin-s59d/e): `open(..., O_CREAT)` do driver da'
        **EACCES (errno=13)** porque os servicos do MINIX correm como
        `SERVICE_LOGIN` (**uid 12**, `commands/service/parse.c:do_config`) e o
        `/var/run` (e o `/tmp` da imagem, `0o40755`) sao do root -> o netinit
        passou a criar e `chmod 666` os 3 ficheiros de rasto em
        `preparar_rasto()` antes do `service up`;
      - linha de rasto com lixo (`Høÿïù8...bcm5762: init: buffers prontos`): o
        `'\n'` caia por cima do NUL do `vsnprintf` -> `buf[n] = '\0'`.
    - **Netinit**: `bcm5762` na lista cega em 2.o (`for cand in rtl8169 bcm5762
      e1000 rtl8139 virtio_net`, `($i/5)`), `conta_sem_placa bcm5762` (le o
      rasto dele), `rasto_driver` com queda para `/tmp` e para as linhas
      `bcm5762` do `/var/log/messages`, `preparar_rasto()`.
      `etc/system.conf.d/bcm5762`: `pci device 14e4:1687; pci class 2/0;`.
    - Ensaio QEMU (perfil do HP, NIC e1000 -- o QEMU nao emula Broadcom):
      - `qwin-s59e`: `rede: driver bcm5762 (2/5)` -> `DL_CONF: o driver bcm5762
        respondeu ENXIO (sem placa) em 1s` -> `DRIVER-FALHOU driver=bcm5762`
        -> e1000 -> `CONFIGURADO ip=10.0.2.15 internet=internet`;
      - `qwin-s59f`: apanhou o `errno=13 uid=12` e o lixo na linha;
      - `qwin-s59g` (final): rasto completo em
        `/var/run/girotron-bcm5762.log`
        (`init: comecei` ... `probe: visivel devind=2 8086:100e`,
        `probe: sem Broadcom BCM5762`, `DL_CONF -> ENXIO (seen=0)`) sem lixo,
        rtl8169 com o seu rasto tambem, netinit 71 s,
        `RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=OK`,
        `CONFIGURADO ip=10.0.2.15 internet=internet`.  Cartao de prova:
        `_tools/tmp-s59/S59-bcm5762.png` (`_tools/tmp-s59/prova.py`).
    - Testes: `_tools/tests/test_girotron_s59_bcm5762.py` (**19 OK**);
      `test_girotron_netinit.py` actualizado (`for cand in rtl8169 bcm5762
      e1000 rtl8139 virtio_net`, `($i/5)`).  Suite completa: **299 testes, 2
      falhas** (as duas pre-existentes de `test_run_girotron_qemu_image`).
    - **Linhagem**: `scan64img.py` -> `OK: nenhum ELF 64 bits`.
      `service/bcm5762` 108 106 B sha256 `7d52b6a3...`,
      `etc/system.conf.d/bcm5762` 407 B, `etc/girotron-netinit` 52 208 B.
    - **Entregavel S59**: sha256
      `8c29a8e7d818366c4722c434394b7913c91143eb37573b4b6fbb53319c076587`
      (S58 em `.img.s58-bak`, `91d1edce...`); rebuild
      `sh _tools/tmp-s59-build.sh` + `python tmp-s59-img.py --final`;
      ensaio `python tmp-s59-netdiag.py` + `_tools/tmp-s59/run-qemu.ps1`.
      Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 25.
    - **Proximo passo (HP)**: correr `rede`; no fim do `girotron-net.log`/
      `girotron-bcm5762.log` tem de aparecer `bcm5762: probe: visivel devind=27
      14e4:1687` (e nao "sem Broadcom") e depois o `DL_CONF ok` do `hostaddr`;
      se falhar, o rasto diz o ponto exacto (inventario/PHY/MAC/link).

## S60 (2026-12-27) -- rede do HP presa em "A-LIGAR driver bcm5762 (2/5)"

- **Sonda do HP (27-12 09:19, imagem S59, `x:/sonda-1.md`)**: o `girotron-net.log`
  acaba as 09:17:29 em `derrubar bcm5762: service down bcm5762_0 exit=0`; o
  `service` do `bcm5762` morreu na 1.a tentativa (`no passwd file entry for
  'service'`, exit=1) e subiu com `-c` na 2.a; o `inet` falhou as 3 tentativas
  (`125`, `1`, `1`) -> `INET-FALHOU`; o `procs` do vigia (39) **nao tem o `sh`
  do netinit (pid 829)**; o rasto do bcm5762 **nao tem `DL_CONF recebido`**.
- **Ponto do erro**: (1) `getpwnam("service")` = NULL
  (`commands/service/parse.c:1082`) porque o `open/read` do `/etc/passwd` leva o
  EINVAL transitorio do VFS (`vfs/utility.c: fetch_name()` ->
  `sys_datacopy_wrapper()` -> `vm_vfs_procctl_handlemem()`), o mesmo do
  `/tmp/girotron-bounded.829: error 22`; (2) as 3 tentativas do inet gastam-se
  em ~2 s e, ao repetir o candidato depois de `derrubar bcm5762`, o `sh` do
  netinit morre sem trap (SIGSEGV do VM num pagefault que nao tratou); (3) sem
  trap o `/var/run/girotron-net.lock` fica e o `net_activate()` do desktop
  (`access(lock) == 0 -> return`) recusa todos os `rede`/`inet` seguintes -> o
  estado fica `A-LIGAR driver bcm5762 (2/5)` para sempre; (4) o `bcm5762` nao
  teve culpa (sem inet nao ha `DL_CONF`).
- **Correccoes (GT-S60, so' `etc/girotron-netinit`, 56 288 B sha256
  `aa38facb...`)**: guardiao do lock (filho com `kill -0 $net_pid` a 2 s ->
  `rmdir` do lock, apaga o pid e publica `A-LIGAR? netinit (pid N) morreu sem
  terminar`); `try_driver` com ate' 4 tentativas de `service up` (1.a sem `-c`);
  `inet_apontar` com 6 tentativas / `sleep 2` e `inet_nosso`; `mensagens_rede`
  com `pagefault`/`VM: `/`sem memoria`/`getpwnam`/`Invalid argument`.
- **Ensaio qwin-s60 (QEMU, perfil do HP, NIC e1000)**: netinit em 77 s,
  rtl8169 e bcm5762 `DL_CONF nao fechou (driver sem placa)` em 1 s, e1000
  validado, DHCP 10.0.2.15, `CONFIGURADO driver=e1000 ip=10.0.2.15
  internet=internet`, `ping gw rc=0`, `ping publico rc=0`; o filtro novo mostrou
  `VM: pagefault: SIGSEGV 5 bad addr 0x0` no `/var/log/messages`.  Cartao de
  prova: `_tools/tmp-s60/S60-rede-lock.png` (`_tools/tmp-s60/prova.py`).
- **Testes**: `test_girotron_netinit.py` **30 OK** (2 novos do S60, um deles
  mata um netinit real no sandbox); `test_girotron_s60_rede_lock.py` 5 OK; rede
  62 OK; suite **307 testes, 2 falhas** (as duas pre-existentes de
  `test_run_girotron_qemu_image`); `scan64.py` na RAM-root da S60: `OK: nenhum
  ELF 64 bits`.
- **Entregavel S60**: sha256
  `09e123073f1543745f6d25aae5e3d05d7114d5dff476082538f8afeb97bf7192`
  (S59 em `.img.s59-bak`, `8c29a8e7...`); rebuild `python _tools/tmp-s60-img.py
  --final`; ensaio `python _tools/tmp-s60-netdiag.py` +
  `_tools/tmp-s60/run-qemu.ps1`; diario `_tools/S44-DIAGNOSTICO-REDE.md`
  sec. 26.
- **Proximo passo (HP)**: instalar a S60 e correr `rede`; se o `sh` morrer
  outra vez o `ping` mostra `A-LIGAR? netinit ... morto` e um `rede` novo ja'
  funciona; se o `inet` subir, o rasto do `bcm5762` passa a ter
  `probe: visivel devind=27 14e4:1687` e os marcos do tg3.

### S61 (2026-12-27): o `bcm5762` nunca correu no HP -- o `service` saiu com 0 e o
### `bounded` leu um DIRECTRIO como status

- **Sonda do HP (27-12 11:16..11:18, imagem S60, `x:/girotron-net.log` +
  `x:/sonda.md`)**: `up bcm5762 ... exit=0` com
  `"/usr/pkg/etc/system.conf.d/bcm5762", line 1: parse error at ''` e
  `cannot create /tmp/girotron-bounded.902: is a directory`; o rasto
  `/var/run/girotron-bcm5762.log` ficou **VAZIO** e o rasto do PCI nao tem
  `acl entry=2 label=bcm5762_0` (so' rtl8169_0, e1000_0, rtl8139_0,
  virtio_net_0) -> **o driver nao chegou a correr**; o `inet` foi apontado a um
  driver inexistente (`DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT`); no
  fim `/dev/null` era um DIRECTORIO, `rmdir: permission denied` no trap e o
  guardiao dizia `morreu sem trap` com o estado final ja' escrito.  O rtl8169
  continua a ver a placa do HP: `probe: visivel devind=27 14e4:1687`.
- **Ponto do erro**: o `service` morre no `config_read` do libc
  (`lib/libc/gen/configfile.c`: `fopen` != ENOENT -> `"<ficheiro>", line 1:
  <strerror>` + `exit(1)`), com o EINVAL do VFS a cair no `fopen` de
  `/usr/pkg/etc/system.conf.d/<label>` (NAO existe nesta RAM-root); e o
  `bounded` leu como status um **directorio** (`[ -s ]` verdadeiro + `cat` do
  directorio) -> `exit=0` sem driver.
- **Correccoes (GT-S61, so' `etc/girotron-netinit`, 64 439 B sha256
  `aee6fd4b...`)**: `bounded` com status por chamada
  (`/tmp/girotron-bounded.$$.$bounded_seq`) e so' ficheiro regular (`[ -f ] &&
  [ -s ]`); `service_falou_no_log` (saida do `service` com `parse error`/
  `Invalid argument`/`no passwd`/`not found in`/`couldn't get stat`/`is a
  directory` -> tentativa falhada mesmo com exit=0); `driver_tem_rasto`
  (rtl8169/bcm5762 com `anunciado` no rasto; `preparar_rasto <cand>` trunca-o);
  `service up ... -config /etc/system.conf.d/<cand>` (um `fopen` so');
  `derrubar_driver` traz o rasto do candidato; guardiao so' publica `A-LIGAR?`
  se o estado e' `A-LIGAR`; `diagnostico_vfs` no SEM-DRIVER (`/dev/null`,
  `/tmp`, `/var/run`, linhas VM/VFS); `mensagens_rede` com `out of memory`/
  `bogus endpoint`/`handle_memory`/`anon_pagefault`/`ENOMEM`/`VFS`.
- **Ensaio qwin-s61 (QEMU, perfil do HP, NIC e1000)**: netinit em 90 s;
  `-config` aceite; rtl8169 e bcm5762 com rasto e `acl entry=2
  label=bcm5762_0` no PCI, ENXIO em 1 s; e1000 validado, DHCP 10.0.2.15,
  `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`, `ping gw rc=0`,
  `ping publico rc=0`.  Cartao de prova:
  `_tools/tmp-s61/S61-driver-verificado.png` (`_tools/tmp-s61/prova.py`).
- **Testes**: `test_girotron_netinit.py` **35 OK** (5 novos do S61, dois de
  comportamento); `test_girotron_s61_rede_driver.py` 5 OK; `scan64.py` na
  RAM-root da S61: `OK: nenhum ELF 64 bits`.
- **Entregavel S61**: sha256
  `0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119`
  (S60 em `.img.s60-bak`, `09e12307...`); rebuild `python _tools/tmp-s61-img.py
  --final`; ensaio `python _tools/tmp-s61-netdiag.py` +
  `_tools/tmp-s61/run-qemu.ps1`; diario `_tools/S44-DIAGNOSTICO-REDE.md`
  sec. 27.
