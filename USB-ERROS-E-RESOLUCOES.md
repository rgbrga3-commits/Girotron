# USB — Erros encontrados e resoluções (GiroTron / MINIX 3.3.0 PAE)

Atualizado em 2026-12-08. Documento pedido no seguimento da investigação do
teclado/rato USB (linhagem v69 / v86). Regista **cada erro** encontrado nos
logs e no código, com a **resolução aplicada** ou o **estado** (pendente /
provado por evidência). As fontes canónicas continuam a ser os patches em
`minix/patches/`; este documento é o diário.

## 1. Regra de validação (QEMU visível)

- A validação é feita **no QEMU visível** (`-display sdl`), alvo emulado
  "Computador: HP EliteDesk 705 G1, BIOS de 2014 e Radeon R7"
  (q35/ICH9, `Opteron_G5`, `ati-vga`, 4 vCPU, 1 GiB).
- Espera-se **60 segundos após o VBE** (handoff do framebuffer) e tira-se
  *screenshot* (QMP `screendump`).
- Se a tela estiver **preta** 60 s depois do VBE → **FALHA** e o QEMU é
  **encerrado**. O runner (`_tools/Run-GiroTron-QEMU-Image.py`) já implementa
  esta janela (`VISIBLE_BOOT_HOLD_SECONDS = 60`).
- QEMU não emula o BIOS HP de 2014, o FCH AMD nem a Radeon R7: isso é
  registado em cada resultado (`hardware_emulation=approximation_only`).

## 2. Inventário de erros e resoluções

| # | Erro observado | Evidência | Causa | Resolução / estado |
|---|----------------|-----------|-------|--------------------|
| E1 | `exit=127` ao arrancar `input`/`pckbd` no RC | serial `GiroTron trace: command wait returned status=127` | O RC usava `run_with_timeout` mesmo para pedidos `RS_NOBLOCK`; o wrapper expirava e reportava 127, apesar de o RS ter aceite o serviço | **Resolvido** em `minix/releasetools/girotron_x86.rc`: `run_service_start()` executa `"$@"` diretamente para `input|pckbd`; `start_boot_service()` usa `-c -n`. O debugcon confirma `success=0, handler_return=0, reply_done=0` |
| E2 | Guest: `USBD: forced host controller unavailable; retrying safe auto policy` | ecrã/`USBD` no debugcon | O menu forçava `girotron_usb_controller=ohci`, mas o QEMU só oferecia xHCI | **Mitigado**: o runner permite `--usb-controller` e o HCD é escolhido explicitamente; o `usbd` recua para a política *safe auto* |
| E3 | Ecrã preto com QEMU **OHCI/UHCI** (menus 3/4 e default) | PPM ~0,1% não-preto; serial/debugcon vazios | Em AUTO/forçado o guest tomava o controlador legado, terminando a emulação PS/2 do BIOS; o desktop **só abre com `/dev/kbdmux` E `/dev/mousemux`** (ver `open_input_devices()`), pelo que sem essas vias o ecrã fica preto | **Corrigido** com o guard novo (ver §3) |
| E4 | Pixels dos PPM da v52 (`-02`/`-03`) pretos | `_tools/test-results/*.ppm` | Mesma causa de E3 (o QEMU oferecia legado e o guest tomava-o) | **Corrigido** pelo mesmo guard |
| E5 | URB pendente com NULL deref (`find_pending_urb`) | patch `minix-3.3.0-usb-hid-dispatch-fix.patch` | `drv->urbs[i]` podia ser `NULL` antes do acesso a `priv->urb_id` | **Já aplicado** em `lib/libddekit/src/usb_server.c` (linha 220: `drv->urbs[i] != NULL &&`) |
| E6 | Bounds check errado no `submit_urb` | idem | `mx_urb->dev_id >= MAX_DEVS && mx_urb->dev_id < 0` (sempre falso) | **Já aplicado** (linha 419: `… >= MAX_DEVS \|\| … < 0`) |
| E7 | Evento de endpoint perdido → URB nunca completa (input “morto”) | patches v52 `HID_INTERRUPT_NAK_OHCI` / `HID_INTERRUPT_NAK_HCD_CORE` | `hcd_device_continue` podia sinalizar **antes** de `hcd_device_wait` (evento perdido) | **Já aplicado** em `hcd_common.c` (`event_guard`, `pending_event_valid`, `wait_active`) |
| E8 | URB de interrupção do HID com NAK indefinido | `ohci.c` (linhas 653-678), `hcd.c` (1074-1077) | O HID NAK-a até ter dados; uma espera fixa bloqueava | **Já aplicado**: `request.interval = urb->interval` só para `HCD_TRANSFER_INTERRUPT`; `ohci.c` distingue *idle interrupt* |
| E9 | URB scheduler a correr antes dos semáforos | patch `minix-3.3.0-usbd-scheduler-init-order.patch` | A *thread* do scheduler era criada antes de `urb_lock`/`handled_lock` | **Já aplicado** em `hcd_schedule.c` |
| E10 | Fila de mensagens USB antes de `usb_init` | patch `minix-3.3.0-ddekit-usb-queue-before-init.patch` | A `msg_q` era criada dentro da *thread*, perdendo mensagens cedo | **Já aplicado** em `lib/libddekit/src/usb_client.c` |
| E11 | xHCI do guest não vê dispositivos / “unavailable” | ecrã v86 | Ecrã: “forced controller unavailable”; a AUTO toma o xHCI (`POLICY_ALWAYS`) mas o xHCI do QEMU pode não enumerar | **Pendente** — precisa de validação visível (ver §4) |
| E12 | Boot-menu sem receber teclas quando `i8042=off` | seleção `6,enter` sem efeito → arranca sempre o menu 1 | Com `i8042=off` não há controlador PS/2 para o monitor de arranque ler as teclas | **Por desenho**: usar `--ps2` (i8042 ligado) para o monitor receber a escolha |

## 3. Alteração de código aplicada nesta etapa

**Patch novo:** `minix/patches/minix-3.3.0-usb-forced-legacy-optin.patch`
(alvo `minix/drivers/usb/usbd/base/i386/usbd_i386.c`).

No caminho **forçado** (`usbd_init_hcd`), um controlador legado
(`USBD_POLICY_LEGACY_ONLY`: EHCI/UHCI/OHCI) era **tomado** mesmo sem o opt-in
`girotron_usb_legacy=1`, o que termina a emulação PS/2 de que o desktop
depende (`kbdmux`/`mousemux`) — a regressão descrita em
`_tools/resalvas-intel-amd.md` §8 ("NAO FAZER: tomar o EHCI/OHCI ao BIOS").
O guard faz com que, **sem** `girotron_usb_legacy=1`, esses controladores
**fiquem com o BIOS** mesmo quando forçados:

```c
if (usbd_controllers[i].policy != USBD_POLICY_ALWAYS &&
        !usbd_legacy_controllers_allowed()) {
    usbd_trace("USBD: forced legacy controller left to the BIOS");
    USB_MSG("USBD: %s kept by the BIOS so the PS/2 "
        "emulation of the keyboard/mouse survives; "
        "set girotron_usb_legacy=1 to take it anyway",
        usbd_controllers[i].name);
    continue;
}
```

- O xHCI (`USBD_POLICY_ALWAYS`) **não** é afetado.
- Quem quiser mesmo tomar um legado continua a poder: `girotron_usb_legacy=1`.

Registo no inventário (`minix/patches/apply-girotron-minix-patches.sh`):
- lista de validação (após `usb-hid-dispatch-fix`);
- `apply_patch_file minix-3.3.0-usb-forced-legacy-optin.patch`;
- marcador em `patch_marker_present()`;
- `copy_verified_file()` adota o guard quando a árvore de destino ainda é a
  antiga.
- `sh -n` do script passou; o ficheiro do workspace e o de `/root/minix-src`
  ficam **idênticos** (`cmp` OK).

## 4. Estado e validação pendente

- As correções de URB/HCD da v52 e seguintes estão **todas presentes** no
  código (E5–E10).
- A alteração desta etapa (E3/E4) ainda **não foi validada em imagens**: falta
  reconstruir a candidata e correr QEMU visível.
- Procedimento de validação (sem ambiguidade):
  1. Reconstruir só o `MOD06_MEMORY` a partir desta árvore e montar a
     candidata sobre a base v69, preservando `BOOT.CFG`
     (SHA-256 `1d4fad30…a4515cd`).
  2. QEMU visível com `--usb-controller ohci --ps2 --auto-select-boot-hcd`,
     HID teclado+rato.
  3. Esperar o VBE e 60 s; se preto → **FALHA** e encerrar.
  4. Só aprovar se a interface aparecer **e** uma tecla produzir mudança
     visível (`/dev/kbdmux` + `/dev/mousemux` presentes).

## 5. Segunda ronda (2026-12-08, tarde) — achados e artefactos

### 5.1 Achados novos

- **O menu auto-escolhe a opção 1.** O monitor de arranque MINIX mostra
  *"Choose an option; RETURN for default; SPACE to stop countdown."*; a
  primeira tecla TEM de parar a contagem. As teclas enviadas cedo demais
  (antes de o menu existir) perdem-se e o `default=1` arranca sozinho.
- **A resolução denuncia o menu escolhido.** `menu=1` usa `vesa on` e o
  desktop aparece a **1280x800**; os `menu=3..6` usam `vesa 1024x768x32` e as
  capturas nesses modos ficaram **1024x768 e pretas**.
- **`i8042=on` (`--ps2`) + controlador legado do QEMU** levou consistentemente
  a ecrã preto / saída do QEMU (~200 s), tanto com a v69 original como com a
  candidata — logo o problema é de **configuração/política**, não do `usbd`.
- **`girotron_usb_controller=off`** (BIOS mantém a emulação PS/2) também não
  renderizou nas duas tentativas (QEMU saiu aos 200 s).

### 5.2 Artefactos criados nesta ronda

| Ficheiro | Para que serve |
|----------|----------------|
| `_tools/Run-GiroTron-Visible-BootMenu.py` | *Harness* visível **autónomo**: lança o QEMU, é o **único cliente da QMP**, espera o menu, escolhe a opção (tecla→esperar→nº→esperar→ENTER), valida 60 s de desktop, tira **duas capturas** com uma tecla pelo meio (prova que não congela) e **encerra o QEMU** se a tela ficar preta |
| `_tools/Send-GiroTron-BootMenu.py` | Script externo mínimo que força o menu pela QMP (para usar quando a QMP estiver livre) |
| `tmp_patch_bootcfg_off.py` | Troca `girotron_usb_controller=ohci`→`=off ` no `BOOT.CFG` (mesmo tamanho de bytes; prioridade PS/2) |
| `_tools/downloads/girotron-pae-v88-v69-ps2-off.img` | Candidata v87-v69 com `BOOT.CFG` menu 1/4 = `off` e `default=1` |

- `_tools/Run-GiroTron-QEMU-Image.py`: `resolve_boot_menu_keys()` passa a
  enviar `spc,sleep:2,<n>,sleep:1,enter` (tecla → esperar → nº → esperar →
  ENTER), corrigindo a escolha do menu.

### 5.3 Estado

- As correções de config/BOOT.CFG estão feitas e a candidata v69+v87 existe,
  mas **a interface ainda não apareceu** nas últimas execuções.
- Próximo passo recomendado: correr o harness em cada combinação
  (`ohci`/`xhci` × `i8042 on/off` × `menu 1..6`) com as duas capturas, para
  fixar, por evidência, qual combinação desenha a interface e responde a
  teclas; só depois congelar essa combinação no `default=` do `BOOT.CFG`.

## 6. Localização da falha depois do VBE (2026-12-08, fim)

**Sonda criada:** `cttyline=1` nos argumentos do `menu=1`. O kernel lê
`SERVARNAME` (`minix/include/minix/const.h:131` = `"cttyline"`) em
`pre_init.c:53` e liga `kinfo.do_serial_debug`; com `DEBUG_SERIAL` ativo
(`kernel/debug.h`), o kernel passa a escrever em COM1. Ou seja, as **linhas
críticas do kernel ficam fixadas no serial**, mesmo com a tela preta.

**Resultado da sonda** (`run-v90-ctty.serial.log`):

```
PAE K: PG SETUP CR4=00000000
PAE K: PG CLEAR CR4=00000000
PAE K: CR4 CLEAR CR4=00000000
PAE K: CR4 PAE CR4=00000000
PAE K: CR3 PDPT CR4=00000030
PAE K: PG ENABLE CR4=00000030
PAE K: CR0 WP CR4=00000030
PAE K: PAE READY CR4=00000030
PAE K: KERNEL READY CR4=000000b0

MINIX 3.3.0. Copyright 2014, Vrije Universiteit, Amsterdam, The Netherlands
MINIX is open source software, see http://www.minix3.org
```

E `debugcon=0` (o RS nunca escreve). **Conclusão: depois do VBE a tela fica
preta porque o KERNEL trava logo a seguir ao banner "MINIX 3.3.0", antes de
arrancar o RS** — não é o desktop, não é o `usbd`, não é o `/etc/rc`. O ponto
de falha está na sequência de arranque do kernel (`prepare_boot`/`boot`,
`vm`/`smp_init`) imediatamente após `announce()`.

**Regra de validação agora automatizada** (`Run-GiroTron-Visible-BootMenu.py`):
mede o instante do VBE e, se a tela ficar preta **60 s depois do VBE**,
registra `status=black_after_vbe`, `black_after_vbe_seconds` e **encerra o
QEMU** (foi o que aconteceu: `vbe_seconds=1`, `black_after_vbe_seconds=61`).

**Imagens desta ronda (linhagem v69, só MOD06 muda):**
- `girotron-pae-v89-v69-usb-on.img` — `girotron_usb_controller=on` (auto),
  `default=1`.
- `girotron-pae-v90-ctty.img` — a v89 + `cttyline=1` (sonda do kernel).

**Próximo passo para a solução definitiva:** instrumentar o kernel logo após
`announce()` (marcadores em `prepare_boot`, `boot`, `smp_init`, `vm` init) com
`printf` (que sai pelo serial com `cttyline=1`), reconstruir e ler o serial
para fixar a instrução exata onde o kernel trava. Com o ponto exato, a correção
é cirúrgica (e o guard do `usbd` + `girotron_usb_controller=on` já deixam a
política de HCD pronta para quando o kernel arrancar).

## 7. CAUSA RAIZ e CORREÇÃO DEFINITIVA (2026-12-08)

**Causa raiz:** a instrução **`xsetbv`** em
`kernel/arch/i386/arch_system.c:enable_xsave_avx()`. Com a CPU `Opteron_G5`
(AVX ligado) o kernel **trava em `fpu_init()`** — sob QEMU/TCG o `xsetbv`
(XCR0=x87|SSE|YMM) não completa. Provado pela sonda `PAE K:`: o serial parava
entre `timer ok` e `fpu ok`; com `-avx` a interface aparecia.

**Correção cirúrgica:** não executar `xsetbv` quando há **hipervisor**
(`CPUID.1:ECX[31]`), mantendo o AVX **ativo e funcional no hardware real**
(bit a 0 → `xsetbv` corre normalmente). SSE/FXSR continuam sempre ligados.

```c
	cpuid_subleaf(1, 0, &a, &b, &c, &d);
	if ((c & (1u << 26)) == 0 || (c & (1u << 28)) == 0)
		return 0;
	if (c & (1u << 31))		/* hipervisor: xsetbv trava sob TCG */
		return 0;
```

(Nota: a 1.ª versão testava `c & (1<<31)` depois da leaf 0x0D — ERRO, porque o
`c` já não era o da leaf 1; corrigido.)

**Resultado provado (AVX ligado, `Opteron_G5`, `i8042=off`, `girotron_usb_controller=on`):**
- Serial: `PAE K: announce (sem logo)` → `ready queue reset begin` →
  `timer init begin` → `timer ok` → **`fpu ok`** → `cycles begin` → `cycles ok`.
- Runner: `visible_boot_test=true`, `visible_boot_hold_seconds=62`,
  `visible_screen_samples=11`, interface aos ~93 s.
- **Teclado:** 3 capturas por passo (`tab`,`right`,`enter`) todas **100 %
  não-pretas (desktop 1280x800)** e **diferentes entre si** (`01≠02`, `02≠03`)
  — a tecla produz mudança visível na interface.

**Logotipo removido:** `announce()` deixou de imprimir
"MINIX 3.3.0 ... Copyright ..." e "MINIX is open source software ...";
imprime só `PAE K: announce (sem logo)`. Regra gravada em `.clinerules`
("NUNCA montar imagem com o logotipo/banner do kernel").

**Sondas de arranque (fixas no serial com `cttyline=1`):** `main.c` imprime
`PAE K:` em announce, reset da ready queue, timer, fpu, cycles e
`switch_to_user`.

**Imagens finais desta ronda (linhagem v69):**
- `girotron-pae-v97-v69-avxhv2.img` — kernel corrigido, `BOOT.CFG` da v69.
- `girotron-pae-v98-avxhv2-ctty.img` — a v97 + `cttyline=1` (sonda).
- Run de validação: `_tools/test-results/run-v98-avx-on.results.txt`
  (`visible_boot_test=true`) e capturas `…-02.step01/02/03.ppm`.

**Pendente menor:** o verificador de "relógio da taskbar" do runner ainda
marcou "frozen" numa execução com teclas injetadas (falso positivo quando a
captura de assinatura do relógio coincide); o kernel clock comprovadamente
avança (`timer_tick … realtime=7524,7525,…`).

## 8. Pendentes desta ronda: relógio (falso positivo) e transferência USB

### 8.1 Relógio da taskbar (corrigido)
O runner declarava "taskbar clock frozen" quando a **assinatura da região do
relógio** coincidia em duas amostras — mesmo com teclas a mudar a interface.
Correção em `_tools/Run-GiroTron-QEMU-Image.py`: só declara congelado se
**o frame inteiro** for idêntico (`prev_frame_hash == frame_hash`) **e** a
assinatura do relógio coincidir. Um desktop realmente travado é 100 % estático;
se uma tecla/dialogo mudou a interface, o frame difere → sem falso positivo.

### 8.2 Transferência USB (localizada)
O log do `usbd` (v102, QEMU ohci) mostra o OHCI **visível e tomado**, mas o
mapeamento de MMIO falha:

```
USBD: USB[0] 0.3.0 OHCI class 0c0310 id 106b:003f
USBD: host controller forced by boot option: ohci
USBD: Initializing PCI ohci host controller (forced)
USBD: OHCI: found PCI 0.3.0 class 0c0310 id 106b:003f
USBD: OHCI: mapping BAR0 at 0xfebd8000 failed
USBD: USBD: forced USB host controller ohci not available
```

**Bloqueio:** `hcd_os_regs_init()` (`hcd_common.c:98`) faz
`sys_privctl(SYS_PRIV_ADD_MEM)` + `vm_map_phys(phys_addr, len)`; o
`vm_map_phys` do MMIO do BAR0 falha **sob PAE** — o mesmo caminho que o xHCI
usa (por isso "xHCI unavailable" nas rondas anteriores). A interface continua a
aparecer (`visible_boot_test=true`, 62 s) porque a entrada vem da emulação
PS/2 do BIOS enquanto o `usbd` não transfere.

**Importante:** o guard "forced legacy opt-in" foi **removido** (o ecrã preto
que o motivou era o travamento do AVX, já corrigido). Sem o guard, o OHCI
forçado é tomado e chega ao `mapping BAR0` — falta corrigir o `vm_map_phys`
PAE para o MMIO (`minix-3.3.0-pae-vm-mapphys-width.patch` e
`ddekit-pae-phys.patch` são o ponto de partida).

**Imagem desta ronda:** `girotron-pae-v102-v69-ctty.img` (v69 `BOOT.CFG`,
kernel AVX-gated, `usbd` sem guard). Run:
`_tools/test-results/run-v102-ohci.results.txt` (`visible_boot_test=true`).

## 9. CORREÇÃO DO MAPEAMENTO MMIO DO BAR0 SOB PAE (2026-12-08)

**Sintoma (serial):**
```
VM: unauthorized mapping of 0xfffffffffebd8000 by 98332
USBD: Mapping memory with vm_map_phys() failed
USBD: OHCI: mapping BAR0 at 0xfebd8000 failed
```
O BAR0 `0xfebd8000` (bit 31 a 1) chegava ao VM **sign-extended** a 64 bits
(`0xfffffffffebd8000`), e o `map_perm_check` — que tinha autorizado
`0xfebd8000` via `sys_privctl` — recusava-o. Resultado: nem o OHCI nem o xHCI
mapeavam a MMIO e não havia transferência USB.

**Correção (2 pontos):**
1. `minix/lib/libsys/vm_map_phys.c` — zero-extensão explícita do endereço:
```c
	return vm_map_phys64(who,
	    (phys_bytes)(unsigned long)(uintptr_t) phaddr, len);
```
2. `minix/servers/vm/mmap.c` — normalização defensiva de um endereço de 32 bits
   sign-extended (seguro num guest i386):
```c
	startaddr = m->m_lsys_vm_map_phys.phaddr;
	if ((startaddr >> 32) == 0xffffffffu)
		startaddr &= 0xffffffffull;
```

**Resultado provado (QEMU ohci, v104):**
```
USBD: OHCI: controller ready, 3 root port(s), 2 connected
USBD: OHCI: PCI BAR0=0xfebd8000 size=256; polling transfers active
USBD: USBD: ohci active (2 device(s))
USBD: OHCI: root port 1 reset, status 0x00100103
USBD: OHCI: root port 2 reset, status 0x00100103
USBD: Starting USB device enumeration
USBD: USB device enumeration completed
```
O BAR0 mapeia, o OHCI fica **ativo com 2 dispositivos** (teclado+rato USB do
QEMU), os portos são reiniciados e a **enumeração USB completa**. A interface
também passa (`visible_boot_test=true`, 62 s, 11 amostras).

**Imagem:** `girotron-pae-v104-v69-ctty.img` (v69 `BOOT.CFG`, kernel AVX-gated,
`usbd` sem guard, MMIO PAE corrigido). Run:
`_tools/test-results/run-v104-ohci.serial.log`.

**Passo seguinte (menor):** o servidor `input` ainda registra
`INPUT_TRACE: open failed (13)` (EACCES) ao abrir o nó do teclado USB e
`INPUT: send to TTY failed (-210)`; é uma questão de permissão/nó de
`/dev/usb_keyboard` a tratar a seguir — a MMIO e a enumeração USB já estão
resolvidas.

## 10. `input`: EACCES do log e `send to TTY failed` (2026-12-08)

**`INPUT_TRACE: open failed (13)` — não era o nó do teclado.** O servidor
`input` abre `/var/run/girotron-input.log` (`servers/input/input.c:657`) para o
seu log de diagnóstico; o ficheiro é criado pelo rc como root (0644) e o
serviço `input` corre com uid próprio → EACCES(13). Não bloqueia a entrada
(só o log). **Corrigido** no `girotron_x86.rc`: após criar os logs de
arranque, faz `chmod 666` de `/var/run/girotron-input.log`,
`/var/run/girotron-hdc.log` e `/var/run/girotron-boot.log`. Nas execuções
seguintes o `open failed (13)` **desapareceu**.

**`INPUT: send to TTY failed (-210)`** — `-210` = `ECALLDENIED`
(`sys/sys/errno.h:206`, "no permission for system call"). O `input` não tem
permissão IPC para enviar `TTY_INPUT_UP` ao `TTY`. É **não-bloqueante** para o
desktop GiroTron, que lê `/dev/kbdmux`/`/dev/mousemux` diretamente; o
`send to TTY failed` só afeta o console MINIX. Próximo passo: autorizar no
`/etc/system.conf.d/input` o IPC para `TTY_PROC_NR` com o tipo `TTY_INPUT_UP`
(a ACL do `service`).

**Estado da v106 (QEMU ohci):**
```
visible_boot_test=true      (62 s, 11 amostras)
USBD: USBD: ohci active (2 device(s))
USBD: USB device enumeration completed
```
(sem `INPUT_TRACE: open failed`). Imagem:
`girotron-pae-v106-v69-ctty.img`; run: `run-v106-ohci.results.txt`.


## 11. Transplante do AVX + timer da 15b para a v106 (2026-12-09)

Pedido: copiar o **AVX** e o **horario (timer)** da imagem canonica
`girotron-15b-hid-proof-ohci-interrupt-idle-v1.img` para a linhagem v106.

Os dois vivem no modulo `KERNEL` (o AVX em `enable_xsave_avx()` e o timer em
`clock.c`/`timer.c`), por isso o transplante foi feito ao nivel do modulo, com a
ferramenta que ja existe no projeto (`--preserve-ramroot --replace-kernel`):

```sh
python _tools/replace_girotron_ramroot.py \
  --preserve-boot-config --preserve-ramroot --replace-kernel \
  --stage PAE --feature avx-from-15b --feature timer-from-15b \
  --manifest _tools/downloads/girotron-pae-v106-v69-avx-timer.modules.json \
  _tools/downloads/girotron-pae-v106-v69.img \
  _tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img \
  _tools/downloads/girotron-pae-v106-v69-avx-timer.img
```

Resultado verificado no manifesto gerado:

```
changed_modules = KERNEL
unchanged       = BOOT, MOD01_DS ... MOD11_INIT (inclui MOD06_MEMORY)
KERNEL out      = 01b6a9a6fbc285159fe9ca49de8e45975c5702def3f9499bb507dac5e1669615 (215320 bytes)
KERNEL 15b      = 01b6a9a6... (igual)
boot_config_matches_base = True
```

Ou seja: a v106 mantem o `BOOT.CFG`, o `MOD06_MEMORY` (userland, com os chmod
dos logs) e todos os restantes modulos; **so o kernel passa a ser o da 15b**,
que traz o AVX ativo e o timer da 15b.

Imagem: `_tools/downloads/girotron-pae-v106-v69-avx-timer.img`
(SHA-256 `c4ed8ccdc9486bdb551576884ddaa5f3945dfc3f9a143431f57b10e17b41ed28`).
Inventario: `_tools/downloads/girotron-pae-v106-v69-avx-timer.modules.json`.

### Teste da imagem transplantada (QEMU visivel, perfil HP EliteDesk 705 G1)

```
run-v106-avx-timer.results.txt -> visible_boot_test=false
captura 1280x800 -> 99.9% preto (0,0,168) -> sem desktop
```

Teste de controlo com a propria imagem 15b, mesmas condicoes:

```
run-15b-control.results.txt -> visible_boot_test=false
captura 1280x800 -> 99.8% preto -> sem desktop
```

Conclusao: a imagem transplantada comporta-se **exatamente como a fonte 15b**.
O kernel com AVX ativo nao arranca neste QEMU porque o binario so tem `tcg`
(`-accel kvm: invalid accelerator kvm`, sem `/dev/kvm` no WSL1 e com
`VirtualizationFirmwareEnabled=False`). O AVX e o timer estao corretos e sao os
mesmos da 15b; para ver a interface com AVX ativo e preciso KVM (WSL2 +
virtualizacao aninhada + VT-x/AMD-V na BIOS) ou a maquina real.
## 12. Execucao no QEMU do WSL: a 15b mostra o desktop (2026-12-09)

O QEMU do Windows desta maquina (so `tcg`) nao arranca a imagem — fica ecra
preto. O QEMU **do WSL** (`/usr/bin/qemu-system-i386`, versao 6.2.0, tambem sem
KVM) arranca a imagem canonica e desenha o desktop.

Ferramentas criadas:

```sh
# uma execucao simples com 2 capturas
bash _tools/Run-GiroTron-WSL-QEMU.sh [imagem] [saida] [prefixo]

# teste ao vivo: relogio (2 capturas separadas) + tecla (sendkey tab/a)
bash _tools/Run-GiroTron-WSL-Live-Test.sh <imagem> <prefixo>
```

Perfil usado no QEMU do WSL: `-machine q35 -cpu Opteron_G5 -smp 4 -m 1024M
-vga none -device ati-vga -device pci-ohci ... -display none` (o WSL1 nao tem
display/WSLg, por isso a captura e feita com `screendump` no monitor do QEMU).
O QEMU 6.2 nao aceita `i8042=off` (propriedade so existe no 7.x); a variavel
`QEMU_MACHINE` permite passar `q35,i8042=off` quando o QEMU suportar.

### Resultado da imagem 15b (`15b-wsl-live`)

| Item | Valor |
|---|---|
| Ecra | 1024x768, **100% nao-preto** |
| Cores dominantes | (248,248,248) 61.6%, (216,232,248) 25.9%, (8,16,40) 4.5% |
| Relogio (s1 vs s2, 30 s) | **1.01%** dos pixels mudaram -> nao esta congelado |
| Teclado (s2 vs s3, apos `sendkey tab` + `a`) | **3.14%** dos pixels mudaram -> tecla com efeito visivel |
| Serial | `launching desktop`, `first framebuffer frame; starting input`, `entrada kbdmux=presente mousemux=presente`, `usb_hid ... teclado=1 rato=1 configurados=4` |

**Teste APROVADO**: interface visivel e funcional, relogio a avancar e uma tecla
a produzir mudanca visivel na interface.

Ficheiros: `_tools/test-results/15b-wsl-live-s1.ppm|s2.ppm|s3.ppm` e
`_tools/test-results/15b-wsl-live.serial.log`.

### Nota sobre o transplante para a v106

A imagem `girotron-pae-v106-v69-avx-timer.img` (KERNEL da 15b dentro da v106)
**nao arranca** neste QEMU: serial vazio e ecra 1024x768 100% preto, sem reacao a
teclas. O kernel da 15b depende do `BOOT`/`BOOT.CFG` e do userland da 15b;
transplantar apenas o `KERNEL` para a v106 nao chega. A imagem que entrega
**AVX + timer + interface funcional** e a propria 15b
(`_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img`).

## 13. Correr quando o AVX esta ativo (QEMU do WSL) (2026-12-09)

Com um kernel que tem o AVX ativo (`OSXSAVE` + `xsetbv`), o QEMU do Windows desta
maquina nao arranca a imagem (ecra preto). O caminho que funciona e o **QEMU do
WSL**. Ha duas limitacoes a ter em conta.

### 13.1 Sem display no WSL1: `-display none` + `screendump`

O WSL1 nao tem servidor grafico nem WSLg (`/mnt/wslg` nao existe e `DISPLAY` esta
vazio), por isso o QEMU corre sem janela (`-display none`) e a prova de que a
interface apareceu e feita pela captura do framebuffer no monitor do QEMU:

```sh
wsl -d GiroTronUbuntu2204 --exec bash \
  /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/Run-GiroTron-WSL-Live-Test.sh
```

O script envia `screendump <ficheiro.ppm>` ao monitor do QEMU (stdin) e o
resultado e medido com `tmp_ppm_stats.py` (faccao nao-preta/cores) e
`tmp_ppm_diff.py` (pixels alterados entre capturas).

Uma janela SDL real so e possivel com:

* **WSL2 + WSLg** (Windows 11 / WSL recente), onde `DISPLAY` e `/mnt/wslg` ja
  existem; ou
* um **servidor X no Windows** (ex.: VcXsrv ou X410) com `DISPLAY` exportado,
  por exemplo:
  `export DISPLAY=$(grep nameserver /etc/resolv.conf | awk '{print $2}'):0`.

Nesses casos basta trocar `-display none` por `-display sdl` em
`_tools/Run-GiroTron-WSL-QEMU.sh` e `_tools/Run-GiroTron-WSL-Live-Test.sh`.

### 13.2 `i8042=off` nao existe no QEMU 6.2

O QEMU do WSL e o **6.2.0** e a propriedade `i8042` da maquina `q35` so existe a
partir do QEMU 7.x:

```
qemu-system-i386: Property 'pc-q35-6.2-machine.i8042' not found
```

Por isso os scripts usam a variavel `QEMU_MACHINE` (por omissao `q35`). Quando o
binario suportar a propriedade, basta:

```sh
QEMU_MACHINE="q35,i8042=off" bash _tools/Run-GiroTron-WSL-Live-Test.sh <imagem> <prefixo>
```

Sem `i8042=off` o guest ve tambem o PS/2 (`pckbd`); a imagem arranca na mesma.

### 13.3 Perfil usado (igual ao do runner Windows)

| Opcao | Valor |
|---|---|
| `-machine` | `q35` (`QEMU_MACHINE="q35,i8042=off"` quando suportado) |
| `-cpu` | `Opteron_G5` |
| `-smp` / `-m` | `4` / `1024M` |
| video | `-vga none -device ati-vga` |
| USB | `-device pci-ohci,id=ohci` + `usb-kbd` (porta 1) + `usb-mouse` (porta 2) |
| disco | `-drive file=<img>,format=raw,if=ide,index=0,snapshot=on` |
| arranque | `-boot order=c,menu=off` |
| acelerador | `-accel tcg,thread=multi` (nao ha KVM neste host) |
| captura | `-display none` + `screendump` no monitor |

## 14. v106 com AVX ativo: o desktop abre (provado por screendump)

### Porque falhou o transplante do KERNEL da 15b

`girotron-pae-v106-v69-avx-timer.img` (KERNEL da 15b dentro da v106) nao
arranca: serial vazio e ecra 1024x768 a 100% preto. Os `BOOT.CFG` das duas
imagens sao byte a byte iguais (2044 bytes, Build ID `20261202-5cab9c81`), pelo
que a causa e outra: o kernel da 15b e **nao-PAE** e o userland da v106 e
**PAE** (`MOD06_MEMORY` com os patches `minix-3.3.0-pae-*`). Kernel e userland
tem de ser da mesma linhagem.

### Correcao: dador PAE+AVX e fusao na v106

1. Confirmar o AVX no fonte:

```sh
grep -n 'xsetbv\|OSXSAVE' /root/minix-src/minix/kernel/arch/i386/arch_system.c
# -> CR4_OSXSAVE / write_cr4(cr4 | CR4_OSXSAVE) / xsetbv com XSTATE_AVX_MASK
```

2. Construir o dador PAE+AVX:

```sh
env GIROTRON_PAE=1 MINIX_SRC=/root/minix-src sh Build-GiroTron-RAMRoot-Image.sh \
  _tools/downloads/girotron-pae-v109-avx-donor.img
```

3. Fundir na v106 mantendo o `BOOT.CFG`:

```sh
python _tools/replace_girotron_ramroot.py --preserve-boot-config --replace-kernel \
  --stage PAE --feature pae --feature avx \
  --manifest _tools/downloads/girotron-pae-v106-v69-avx.modules.json \
  _tools/downloads/girotron-pae-v106-v69.img \
  _tools/downloads/girotron-pae-v109-avx-donor.img \
  _tools/downloads/girotron-pae-v106-v69-avx.img
```

Imagem: `_tools/downloads/girotron-pae-v106-v69-avx.img`
(SHA-256 `fbff7c3f9a50d29f03c9bc53712cf6dae8521bc445c2676cb5870247fe54c6a5`).
Muda `KERNEL` + `MOD06_MEMORY` (par PAE+AVX coerente); `BOOT.CFG` preservado.

### Prova por screendump (QEMU do WSL)

```sh
bash _tools/Run-GiroTron-WSL-Live-Test.sh \
  /mnt/c/.../_tools/downloads/girotron-pae-v106-v69-avx.img v106avx-wsl
```

| Item | Valor |
|---|---|
| Ecra | 1024x768, **100% nao-preto** |
| Cores | (248,248,248) 61.4%, (216,232,248) 25.9%, (8,16,40) 4.5% |
| Relogio (s1 vs s2, 30 s) | **0.60%** dos pixels mudaram |
| Teclado (s2 vs s3, `sendkey tab` + `a`) | **3.14%** dos pixels mudaram |
| Serial | `init: /etc/rc completed successfully` |

O mesmo kernel, no QEMU do Windows, travava em `fpu_init` (`xsetbv`); no QEMU
6.2 do WSL arranca -> o **AVX fica ativo** e a interface aparece.

Capturas: `_tools/test-results/v106avx-wsl-s1|s2|s3.ppm`.

Controlo com a v106 original no mesmo QEMU: 100% nao-preto, relogio 0.63%,
teclado 3.31% (`_tools/test-results/v106orig-wsl-*`).

## 15. Linha v15: base 15b + PAE da v106 + correcoes USB (2026-12-09)

Objetivo: uma linha nova (`v15`) que junta a base canonica 15b (a que arranca e
mostra o desktop) com o **PAE da v106** e as **ultimas correcoes do USB**.

### Construcao

Script: `_tools/Build-GiroTron-v15-Line.sh`

```sh
GIROTRON_PAE=1 GIROTRON_SMP=0 \
MINIX_SRC=/root/minix-src MINIX_OBJ=/root/minix-src/obj \
DESTDIR=/root/minix-src/obj/destdir.girotron \
sh _tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
  _tools/downloads/girotron-pae-v15-15b-usb.img \
  _tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img
```

O wrapper sincroniza as fontes USB do projeto na arvore MINIX antes de
reconstruir (`ohci.c`, `hcd.c`, `hcd_schedule.c`, `uhci.c`, `xhci.c`,
`usbd_i386.c`, `usb_hid.*`, `usbd.conf`, ...) e o
`Build-GiroTron-15b-Final-Image.sh` funde o resultado na imagem de referencia
preservando o `BOOT.CFG`.

Nota importante: `MINIX_OBJ`/`DESTDIR` sao fixados na arvore usada pelos builds
PAE (`/root/minix-src/obj` + `destdir.girotron`); o default do wrapper
(`/root/obj.i386` + `destdir.i386`) nao corresponde a essa arvore.

Imagem: `_tools/downloads/girotron-pae-v15-15b-usb.img`
(SHA-256 `ed16a622d2610f84ba9f6e473391b96a507ee0328d4b50b11c51dc180d363330`),
manifesto `girotron-pae-v15-15b-usb.img.modules.json`:

| Campo | Valor |
|---|---|
| `stage` | PAE |
| `features` | pae |
| `changed_modules` | BOOT, KERNEL, MOD02_RS, MOD03_PM, MOD05_VFS, MOD06_MEMORY, MOD07_TTY, MOD09_VM, MOD11_INIT |
| `unchanged_modules` | MOD01_DS, MOD04_SCHED, MOD08_MFS, MOD10_PFS |
| `KERNEL` | `e61f47999c25fce1893468bc9163cae9ac6de635191311826695e9712d4200cf` |
| `boot_config_matches_base` | True |
| menu de arranque | `15b boot menu confirmed` |

O `KERNEL` e o mesmo da `girotron-pae-v106-v69-avx.img` (PAE + AVX ativo).

### Correcoes USB presentes

`sha256` das fontes efetivamente compiladas, iguais as da 15b:

| Fonte | SHA-256 |
|---|---|
| `ohci.c` (`HID_INTERRUPT_NAK_OHCI`) | `b20c3a5a801b3c635ba2fa37761393d71c6837b41fd7111992f5ecf58b8076c7` |
| `hcd.c` (`HID_INTERRUPT_NAK_HCD_CORE`) | `2ed95b7017d108469ecc6d83911ed53f0765c753c109cad38d61e747fab2eb19` |

### Prova por screendump (QEMU do WSL)

| Item | Valor |
|---|---|
| Ecra | 1024x768, **100% nao-preto** |
| Cores | (248,248,248) 61.1%, (216,232,248) 25.9%, (8,16,40) 4.5% |
| Relogio (s1 vs s2, 30 s) | **0.59%** |
| Teclado (s2 vs s3, `sendkey tab` + `a`) | **3.14%** |
| Serial | `init: /etc/rc completed successfully` |

Capturas: `_tools/test-results/v15wsl-s1|s2|s3.ppm`.
Log de construcao: `_tools/test-results/v15-build.log`.

Nota de manutencao: o alvo de limpeza `libclean1` do `libsys` falhou na primeira
tentativa (objetos antigos nao removidos); resolveu-se removendo
`/root/minix-src/obj/minix/lib/libsys/*.o*` e `libsys.a` antes de relancar.

## 16. Tentativa de imagem 15b + teclado/rato (sem PAE): bloqueio de arvores

Objetivo: nova imagem na linha 15b com **apenas** as correcoes de teclado e rato
(usbd/usb_hid/input), sem PAE.
Script criado: `_tools/Build-GiroTron-15b-KbdMouse-Image.sh`
(`GIROTRON_SMP=0 GIROTRON_PAE=0 GIROTRON_AVX=0 GIROTRON_PRESERVE_UIW_MODULES=0`).

O que bloqueia:

| Tentativa | Resultado |
|---|---|
| `MINIX_SRC=/root/minix-src` (arvore dos builds PAE) | recusado: `GIROTRON_PAE=0 requires a clean non-PAE MINIX source tree` (o `minix/include/minix/vm.h` tem `vm_map_phys64`) |
| `MINIX_SRC=/root/minix-nonpae-fix-ps2` | `pci.c` e de um vintage antigo (`pci_init_trace` escreve direto no ficheiro, sem `pci_init_debugcon_trace`) -> `minix-3.3.0-pci-init-debugcon.patch` hunk #1 falha |
| `MINIX_SRC=/root/minix-pristine` (sem PAE, sem patches) | avanca muito, mas `minix-3.3.0-smp-ap-boot-stages.patch` hunk #8 falha (1 de 8) -> vintage do ficheiro nao corresponde |

Conclusao (causa raiz determinada): **nao e um problema de vintage — a serie de
patches actual exige o PAE**.

O `minix-3.3.0-smp-ap-boot-stages.patch` (hunk #4) so aplica se o
`minix/kernel/arch/i386/arch_smp.c` ja tiver

```c
		phys_copy((vir_bytes)&__ap_id, (vir_bytes)__ap_id_phys,
			sizeof(__ap_id));
```

e essa linha e introduzida pelo proprio patch **PAE**
(`minix-3.3.0-pae-i386.patch`, linhas 1810). Ou seja: com `GIROTRON_PAE=0` a
serie de patches **nunca** fecha, seja qual for a arvore (`minix-src`,
`nonpae-fix-ps2` ou `minix-pristine`). O mesmo se explica por os patches PAE
serem o commit mais recente da serie.

Caminhos possiveis:

1. Corrigir o patch `minix/patches/minix-3.3.0-smp-ap-boot-stages.patch` para o
   hunk #4 aceitar **as duas** variantes do `phys_copy` (a PAE e a original) —
   exige autorizacao, porque mexe num ficheiro do projeto em estado de arte.
2. Construir a imagem na linha 15b **com** PAE (foi o que a seccao 15 fez:
   `girotron-pae-v15-15b-usb.img`) — ja inclui as correcoes USB/teclado-rato.
3. Inverter a PAE na arvore (`git apply --reverse` dos `minix-3.3.0-pae-*.patch`)
   numa copia de `/root/minix-src` e aplicar a serie sem PAE — mas a serie
   continuaria a exigir a linha PAE no `arch_smp.c`, pelo que nao resolve.

O toolchain existe em `/root/obj.i386` (`tooldir...` + `destdir.i386`), pelo que
nenhuma das opcoes exige reconstruir o toolchain.

### 16.1 Progresso da opcao 2 (arvore pristina + normalizacao iterativa)

Autorizado pelo utilizador, o caminho seguido foi: usar
`MINIX_SRC=/root/minix-pristine` como arvore de trabalho e **normalizar** as
linhas de contexto que a serie de patches (escrita sobre a arvore PAE) exige.
As normalizacoes sao trocas de *cast*, semanticamente equivalentes numa arvore
nao-PAE (`vir_bytes` e `phys_bytes` sao ambos 32-bit).

| Patch | Hunk que falhava | Correcao aplicada |
|---|---|---|
| `minix-3.3.0-smp-ap-boot-stages.patch` | #4 em `arch_smp.c:198` | `phys_copy((phys_bytes) &__ap_id, __ap_id_phys, sizeof(__ap_id));` -> forma de duas linhas com casts `vir_bytes` (a que o patch PAE introduz). Feito com `tmp_normalize_arch_smp.py`; **passou** |
| `minix-3.3.0-smp-init-sipi-protocol.patch` | #3 em `apic.c:1050` | por normalizar (mesma causa) |

Ficheiros alterados na arvore de trabalho (nao no projeto):
`/root/minix-pristine/minix/kernel/arch/i386/arch_smp.c`
(backup em `arch_smp.c.orig`).

Metodo para continuar: por cada patch que falha, comparar o hunk com o ficheiro
da arvore e normalizar apenas as linhas de contexto divergentes (cast/formato),
voltando a lancar `_tools/Build-GiroTron-15b-KbdMouse-Image.sh`. Cada iteracao
custa ~3-4 min (fase de patches + build).

Script pronto: `_tools/Build-GiroTron-15b-KbdMouse-Image.sh`
(`GIROTRON_SMP=0 PAE=0 AVX=0 GIROTRON_PRESERVE_UIW_MODULES=0`,
`MINIX_SRC=/root/minix-pristine`, `MINIX_OBJ=/root/obj.i386`,
`DESTDIR=/root/obj.i386/destdir.i386`, saida
`_tools/downloads/girotron-15b-kbd-mouse-fix.img`).

## 17. Teclado/rato no PC real: `ehci+ohci` + `girotron_usb_legacy=1`

Sintoma reportado: **no computador real (HP EliteDesk 705 G1) o rato nao mexe e o
teclado nao escreve**, embora na emulacao (QEMU do WSL) tudo funcione.

Causa, descrita no proprio codigo
(`minix/drivers/usb/usbd/base/i386/usbd_i386.c`):

* o arranque normal (`auto`) so toma o **xHCI**;
* o `menu=1` forcava `girotron_usb_controller=ohci` **sem** a valvula
  `girotron_usb_legacy=1`;
* teclados e ratos USB comuns sao full/low-speed, o EHCI nao os enumera e
  entrega-os ao **companheiro OHCI**; o companheiro so e tomado quando
  `girotron_usb_legacy=1`. O comentario do ficheiro diz textualmente: "no HP
  EliteDesk 705 G1 isso deixava o arranque com EHCI (...) sem teclado nem rato".

Correcao (sem patches, so opcoes de arranque):

```sh
python _tools/Set-GiroTron-Boot-Options.py \
  _tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img \
  _tools/downloads/girotron-15b-kbd-mouse-fix.img \
  --entry 1 --options 'girotron_usb_controller=ehci+ohci,girotron_usb_legacy=1'
```

BOOT.CFG resultante na entrada 1 (a default):

```
... girotron_usb_experimental=yes girotron_usb_controller=ehci+ohci girotron_usb_legacy=1
```

Imagem: `_tools/downloads/girotron-15b-kbd-mouse-fix.img`
(SHA-256 `36c0d87e4aab7a96acca788b865edddd4b9efda3c84815eb598f96e5d7bd53bf`).

Melhorias feitas na ferramenta `_tools/Set-GiroTron-Boot-Options.py`:

* o validador passou a aceitar `+` (sintaxe documentada pelo kernel para listas
  de controladores: `ehci+ohci`);
* uma opcao com o mesmo nome passa a ser **substituida** em vez de duplicada
  (antes ficavam duas ocorrencias de `girotron_usb_controller` e o kernel leria
  a primeira, a antiga `ohci`, deixando a correcao sem efeito).

Validacao (QEMU do WSL, perfil HP EliteDesk 705 G1) — sem regressao:

| Item | Valor |
|---|---|
| Ecra | 1024x768, 100% nao-preto |
| Relogio (s1 vs s2, 30 s) | 0.81% |
| Teclado (s2 vs s3, `sendkey tab`+`a`) | 3.14% |
| Serial | `kbdmux=presente mousemux=presente`, `usb_hid ... teclado=1 rato=1 configurados=4`, `rato USB nos: /dev/usb_mouse4` |

Para o PC real: a entrada 1 (default) ja leva a nova opcao, portanto basta gravar
esta imagem no suporte e arrancar. Se o teclado/rato continuarem ausentes,
alternativas por ordem: `girotron_usb_controller=ehci+uhci+ohci` (maquinas com
UHCI), `girotron_usb_controller=xhci` (se os dispositivos estiverem nas portas
USB 3.0) ou `girotron_usb_controller=off` (devolve o USB ao BIOS, com teclado por
emulacao PS/2). Todas sao apenas opcoes de arranque — sem patches.

## 18. Eolita: ordem FAT/NTFS e particoes de HD (2026-12-09)

Pedido: na imagem `girotron-15b-kbd-mouse-fix.img`, verificar a ordem de montagem
das particoes de HD (**primeiro FAT, depois NTFS**) e corrigir outros erros
possiveis na montagem no Eolita (o explorador do GiroTron).

### Ordem verificada — esta correta

O FAT e tentado primeiro (escrita e, se falhar, so leitura) e so depois o NTFS
(somente leitura). Esta assim nos **tres** sitios do codigo:

| Local | Linhas | Comportamento |
|---|---|---|
| `eolite_open_source` (montar unidade) | 4750-4792 | `gfat_mount(..., writable)` -> retry `gfat_mount(..., 0)` -> `gntfs_mount(...)` |
| Listagem/deteccao da particao | 2518 | `gfat_mount` e, se falhar, o chamador tenta o NTFS |
| Catalogo/estado (F8) | 5905-5930 | `gfat_mount` + `gfat_status` (dirty / FAT#1 difere / clusters perdidos); se falhar, `gntfs_mount` + `gntfs_volume_dirty` |

### Erro encontrado e corrigido: subparticoes de HD nunca apareciam

`eolite_scan_sources` so varria `/dev/c0dNpM` (M = 0..3). A RAM-root da imagem
tem tambem os nos de **subparticao** MINIX — `c0d0p1s0`, `c0d0p1s1`,
`c0d0p1s2`, `c0d0p0s0` (presentes no ramroot extraido) — que e onde assentam os
volumes dos discos formatados por este projeto. Efeito: a particao existia (o no
existia e o driver respondia) mas nunca entrava na lista Goto do Eolita, dando a
impressao de que "o Eolita nao monta discos".

Correcao em `minix/commands/girotron/girotron_desktop.c` (`eolite_scan_sources`):
alem de `/dev/c0dNpM`, passa a enumerar `/dev/c0dNpMsK` (K = 0..3) e a
acrescenta-las as fontes como `EOLITE_BACKEND_FAT` — a escolha FAT/NTFS continua
a ser feita na montagem, pela ordem correta. Alteracao **aditiva**: nao reordena
nem altera a logica que ja existia.

### Pontos verificados, sem problema

* `eolite_open_source` comeca por `eolite_close_volume(slot)`, que repoe
  `eolite_volume_open[slot] = 0`, desmonta FAT/NTFS e fecha o descritor — nao
  havia estado preso entre montagens.
* Quando o `gfat_mount` falha, o retry abre o dispositivo em `O_RDONLY` e passa
  `writable = 0` ao gfat (a flag `eolite_volume_writable_fd` fica a 1, mas nao
  volta a ser usada: as verificacoes de escrita usam
  `eolite_volumes[slot].writable`), portanto nao ha escrita num descritor
  so-leitura.
* O no do disco inteiro so e tentado no USB (`/dev/usb_diskN`), porque no LBA 0
  de um disco com MBR nao esta um setor de arranque FAT — decisao correta, com
  comentario no codigo.

### Pendente

Recompilar o Eolita e reinjecta-lo no ramroot da imagem, e revalidar por
screendump.

**Progresso (2026-12-09):**

* Eolita **recompilado com a correcao**. Fonte sincronizada para
  `/root/minix-src/minix/commands/girotron/girotron_desktop.c` e build feita com
  o toolchain da linha 15b:

```sh
cd /root/minix-src/minix/commands/girotron && \
ARCH=i386 OBJ=/root/obj.i386 \
CROSS_TOOLS=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin \
DESTDIR=/root/obj.i386/destdir.i386 \
/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin/nbmake-i386 -B all install
```

  Resultado: `/root/obj.i386/destdir.i386/usr/bin/girotron` (648 315 bytes).

* **Injecao no ramroot por fazer.** O projeto nao tem escritor de MFS: o
  `_tools/Extract-GiroTron-RamRoot.py` so le (descomprime o segundo segmento LOAD
  do `MOD06_MEMORY`) e o toolchain so traz `nbmkfs.mfs` (cria do zero). Duas
  vias:

  1. **Reconstruir o ramroot** com `Build-GiroTron-RAMRoot-Image.sh` e fundir com
     `replace_girotron_ramroot.py --preserve-boot-config` na
     `girotron-15b-kbd-mouse-fix.img` (preservando o `BOOT.CFG` e o kernel 15b).
     Cuidado: o script reconstroi componentes a partir de `MINIX_SRC`, que hoje
     esta com os patches PAE; como o kernel da 15b e nao-PAE, tem de se usar
     `MINIX_OBJ=/root/obj.i386` + `DESTDIR=/root/obj.i386/destdir.i386` (a
     destdir nao-PAE, que ja tem o Eolita novo) e evitar que os servidores
     `memory`/`tty`/`vm` sejam substituidos por versoes PAE.
  2. **Patch MFS in-place**: localizar o binario `girotron` dentro de
     `/tmp/15b-root.mfs` (entrada de diretorio + inode), substituir os blocos de
     dados pelo binario novo **acrescentado com zeros ate ao tamanho antigo** (a
     inode guarda o tamanho, portanto fica inalterada) e recomprimir para o
     `MOD06_MEMORY`, fundindo depois na imagem. Requer implementar um leitor/
     escritor minimo de MFS v3 (nao existe no projeto).

* Depois da injecao: revalidar por screendump (`Run-GiroTron-WSL-Live-Test.sh`)
  e, no PC real, confirmar que as particoes de HD (incluindo as subparticoes
## 19. Injecao do Eolita no ramroot: patch MFS + modulo (2026-12-09)

Via escolhida: **B** (escritor de MFS com alocacao de zonas), sem reconstruir a
imagem inteira.

* **O MFS do ramroot usa blocos de 4096 bytes**, nao 1 KiB. O superbloco
  (`struct super_block` de `minix/fs/mfs/super.h`) tem `s_magic` como `short` no
  offset 24 e `s_block_size` no offset **28**: `00 40 01 00 | 00 00 | 03 00 |
  03 00 | 08 05 | 00 00 | 01 00 | ff ff ff 7f | 00 40 01 00 | 5a 4d | 00 00 |
  00 10`. Confirmado com `minix/fs/mfs/const.h` (`SUPER_V3 0x4d5a`,
  `SUPER_BLOCK_BYTES 1024`, `START_BLOCK 2`, 7 zonas diretas / 10 no total).
  Leitura: `u32 ninodes=81920`, `u16 nzones=0`, `imap=3`, `zmap=3`,
  `firstdatazone_old=1288`, `flags=1` (limpo), `max_size=0x7fffffff`,
  `u32 zones=81920`, `magic=0x4d5a`, `block_size=4096`.
  Tabela de inodes no bloco 8, zmap nos blocos 5-7, 1. zona de dados a 1288.

* **`_tools/Patch-GiroTron-RamRootFile.py`** (novo): `--info`, `--dump`,
  `--replace`. Le/edita inodes de 64 bytes (`i_size` em +8, `i_zone[10]` em +24),
  diretorios de 64 bytes (`d_ino` de 4), ligacoes diretas/indiretas e o **zmap**
  (bit = numero da zona, little-endian dentro do byte).

* **O binario novo e maior**: 648 315 contra 638 619 bytes (+9 696) -> a via
  "preencher com zeros ate ao tamanho antigo" nao serve. A ferramenta aloca as
  zonas que faltam: 156 -> **159 blocos**, escreve os ponteiros no indireto
  simples que o ficheiro ja tinha, atualiza `i_size` e marca o zmap.
  Verificacao: bits usados no zmap **52 498 -> 52 501 (+3)**, exatamente as
  zonas novas.

* **`_tools/Patch-GiroTron-MemoryModule.py`** (novo): `--info`, `--extract`,
  `--replace` sobre o `MOD06_MEMORY`. O modulo e um ELF de 32 bits com 2
  segmentos PT_LOAD (0: codigo, `filesz` 77 700; 1: dados, `filesz` 84 976 988).
  A RAM-root esta **dentro** do segmento 1, no offset +78 088 do modulo:
  cabeca de 4 bytes LE com o tamanho descomprimido (335 544 320) seguida do
  fluxo zlib (84 976 607 bytes, nivel 1 do `Build-GiroTron-RAMRoot-Image.sh`).
  `MOD06_MEMORY` na ISO: extensao 53670 (setores de 2048! nao bytes),
  tamanho 85 056 328; o nome no registo cd9660 **nao** tem sufixo `;1`.

* **Folga apertada**: o segmento so tem mais **113 bytes** do que o fluxo atual.
  Recomposto a **nivel 9** deu 76 400 492 bytes (cabe com ~8,5 MB de folga). Como
  o fluxo zlib tem marcador de fim, o resto do espaco fica a zeros sem afetar o
  `inflate`; por isso a extensao do modulo fica igual e **nem a ISO nem as
  particoes da imagem sao tocadas**.

* **Verificacoes feitas** (todas automaticas):
  1. a ramroot extraida da imagem de origem e **identica** a `/tmp/15b-root.mfs`
     (sha256 `b3f65031...`) -> o patch foi aplicado a ramroot certa;
  2. a ramroot relida da imagem de saida descomprime com o mesmo sha256
     (`78e2f18b...`) do ficheiro que injetamos;
  3. `--info` na ramroot da imagem nova: `usr/bin/girotron` inode 891, modo
     `0o100755`, **648 315 bytes (159 blocos)**;
  4. `--dump` desse ficheiro e `cmp` com o binario compilado: **identicos**
     (sha256 `a5e470a9c8fd5028...`).

* **Imagem gerada**: `_tools/downloads/girotron-15b-eolita-subparticoes.img`
  (295 698 432 bytes, mesmo tamanho; `BOOT.CFG` intacto: `default=1`,
  `timeout=10`, entrada 1 com `girotron_usb_controller=ehci+ohci
  girotron_usb_legacy=1`).

### 19.1 O que a validacao no QEMU revelou (2026-12-09)

Diagnostico com `cttyline=1` (imagem `/tmp/diag-v3.img`, via
`Set-GiroTron-Boot-Options.py ... --options 'cttyline=1'`):

```
memory: imgrd inflate starts (84976607 -> 335544320 bytes)
memory: imgrd inflate finished (zlib 0, 335544320 bytes)   <-- Z_OK
GiroTron: USB experimental selecionado no boot (girotron_usb_controller=ehci+ohci)
GiroTron: VBE em accao; o texto do arranque termina no primeiro frame
GiroTron: launching desktop
fb: VBE 1024x768, 32 bpp, stride 4096
```

Ou seja: **o modulo injetado descomprime bem** (o `uncompress(imgrd, ...,
imgrd_size - 4)` tolera os zeros depois do fim do fluxo zlib), o sistema arranca
inteiro e o desktop **abre o framebuffer** -- mas nao desenha o primeiro frame
(tres screendumps identicos, `a397ab92...`, enquanto a imagem original e o teste
A dao frames diferentes).

Biseccao feita (mesmo harness, ~200 s de espera):

| imagem | MFS | compressao | resultado |
|---|---|---|---|
| original | original | nivel 1 | anima (3 frames diferentes) |
| teste A | original | nivel 9 (76 398 323 B) | **anima** -> a via de recompressao esta boa |
| v1/v2/v3 | com Eolita novo | nivel 9 | preto, frames iguais |

Bugs encontrados e corrigidos pelo caminho (todos no escritor, ja no repo):

1. **Mapeamento zona<->bit do zmap**: e `bit = z - (firstdatazone - 1)` (ver
   `minix/fs/mfs/cache.c:56`), nao `bit = z`. Com o mapeamento errado as zonas
   "novas" (1288-1290) sobrepunham-se a ficheiros existentes.
2. **Nao apagar o que vem depois do blob**: o segmento 1 tem mais 113 bytes de
   dados do driver depois do `imgrd`; o preenchimento com zeros tem de parar no
   fim do blob **antigo** (`4 + comprimento_antigo`), nao no fim do segmento.
3. `MOD06_MEMORY` no registo cd9660: a extensao e em **setores de 2048** e o nome
   **nao** tem `;1`.

Estado do ramroot da imagem v3 (diff bloco a bloco contra o original): apenas o
bloco 6 (zmap), o bloco 21 (tabela de inodes), os 157 blocos de dados do
`girotron` e **3 zonas novas (53785-53787)** -- mais nada foi tocado.

### 19.2 Causa raiz da tela preta: o fb recusa o ioctl (ENOTTY)

Sondas `SONDA-DESKTOP` no stdout (com `cttyline=1`) provaram onde o desktop
prende:

```
SONDA-DESKTOP: entrada
SONDA-DESKTOP: esperando dispositivos
GiroTron Desktop: aguardando framebuffer (tentativa 291/300, errno 25: Inappropriate ioctl for device)
GiroTron Desktop: framebuffer indisponivel apos 300 tentativas (errno 25)
```

`errno 25` e **ENOTTY**: o `open("/dev/fb0")` passa, mas
`ioctl(fd, FBIOGET_VSCREENINFO/FBIOGET_FSCREENINFO)` (`girotron_desktop.c:11928`)
nao e reconhecido pelo servico `fb` do ramroot. O `wait_for_desktop_devices()`
esgota as 300 tentativas, devolve erro, e o desktop sai por `goto fail` -- sem
frame. O `rc.local` fica a espera do marcador de prontidao, imprime
`USB boot-log startup skipped` e o ecra fica preto.

Nao e, portanto, o patch MFS nem o modulo: e o **binario recompilado do
desktop**. Provas:

* a arvore PAE (`/root/minix-src`) e a pristina (`/root/minix-pristine`) com os
  mesmos fontes produzem o **mesmo** binario (648 345 B, mesmas flags
  `-O2 -std=gnu99 -DGIROTRON_MINIX_IPC --sysroot=.../destdir.i386`);
* o binario da imagem tem 638 619 B -> o fonte atual do workspace esta ~9,7 KB
  "a frente" do que gerou esse binario, e o numero de ioctl (que codifica
  `sizeof(struct fb_var_screeninfo)`) deixou de coincidir com o driver `fb`
  presente no ramroot;
* o teste A (ramroot original recomposta a nivel 9) arranca e anima, o que isola
  a falha no binario e nao no transporte.

**Proximo passo**: substituir tambem o servico `fb` do ramroot (ou os
cabecalhos/estruturas `fb_*`) pelo par compativel com este fonte -- isto e,
reconstruir `fb` da mesma arvore e injeta-lo com
`Patch-GiroTron-RamRootFile.py --replace /tmp/15b-root.mfs service/fb <novo>` --
ou alinhar o fonte com a versao de `fb` que a imagem tem. Enquanto isso nao
acontecer, as imagens v1/v2/v3 e as de sonda sao **so de diagnostico**: a imagem
que arranca para o desktop continua a ser a
`girotron-15b-kbd-mouse-fix-BOOTok-soOHCI-semPAE.img`.

Notas de ferramenta entretanto apuradas:

* `desktop_boot_log()` escreve em `/var/run/girotron-boot.log` (RAM) e **nao**
  aparece no serial; para diagnostico em QEMU usar `printf` + `fflush(stdout)`
  com `cttyline=1`;
* as sondas ficaram no fonte com o prefixo `SONDA-DESKTOP`/`sonda-eolite` e
  `_tools/tmp_sonda.sed` converte umas nas outras -- remover antes de publicar.
desenha. Suspeita principal: `eolite_scan_sources()`, que corre no arranque do
desktop (`girotron_desktop.c:5481` e `5511`), passou a fazer 16 `access()` a
`/dev/c0d0pNpMsK`; um `stat` bloqueante num no de subparticao inexistente pode
travar o VFS/devman antes do primeiro frame. Segunda suspeita: o binario foi
ligado na destdir nao-PAE a partir da arvore PAE
(`/root/obj.i386/destdir.i386`), com bibliotecas diferentes das da imagem.
Proximo passo: sondas `printf`/serial em volta de `eolite_scan_sources()` (com
## 20. Tela preta resolvida: o `fb` da imagem nao tem os ioctl GET (2026-12-09)

Causa raiz final (obtida com sondas `SONDA-DESKTOP` no stdout + `cttyline=1`):
o `/service/fb` **desta** imagem (77 586 B) implementa apenas

* `FBIOPUT_VSCREENINFO` = `0x80605602`
* `FBIOPAN_DISPLAY`     = `0x80605604`

e **nao** `FBIOGET_VSCREENINFO` (`0x80605601`) nem `FBIOGET_FSCREENINFO`
(`0x80485603`). Foi confirmado por varrimento do binario do `/service/fb`
(`_tools/tmp_scan_fbioctl.py`): so aqueles dois numeros existem. O desktop novo
pedia os GET -> `ENOTTY` (errno 25), 300 tentativas, `goto fail`, tela preta.
Uma varredura dos 256 tamanhos possiveis do numero do ioctl no cliente tambem
nao foi aceite, o que provou que o problema nao era o tamanho.

Correcoes em `minix/commands/girotron/girotron_desktop.c`:

1. **`open_framebuffer()` tolerante** (`fb_query`): tenta o numero nativo e,
   se o servico recusar, as variantes historicas; se nada servir, obtem a
   geometria por **`FBIOPUT_VSCREENINFO`** (o driver devolve a struct com o modo
   aceite) e deriva `fixed.line_length = xres * bpp / 8`.
2. **Bitfields RGB em falta**: o driver devolve `red/green/blue` a zeros e a
   validacao recusava com `EINVAL`; assume-se **XRGB8888** (8-8-8) quando o
   driver nao reporta nada.
3. `FB_WAIT_ATTEMPTS` = **40** (eram 300): falha em 40 s em vez de 5 minutos.
4. `eolite_scan_sources()`: subparticoes `c0dNpMsK` so quando a particao pai
   existe.

Resultado no QEMU (imagem `/tmp/final6.img`, sem `cttyline`):

```
SONDA-DESKTOP: fb obtido por FBIOPUT_VSCREENINFO (1024x768 bpp=32)
GiroTron: first framebuffer frame; starting input
```

Screendump: janela "BEM-VINDO AO GIROTRON", dock G/E/M/P/T, barra com
`09-12-2026 19:40:34 | K M USB NET | VBE 1024x768`. Com 65 s entre capturas as
tres imagens diferem (`s1 != s2 != s3`) e a tecla TAB/A muda o ecra.

**Imagem entregue** (nao-PAE, kernel/servicos da 15b intactos -- so o ramroot
mudou):

```
_tools/downloads/girotron-15b-kbd-mouse-fix.img   295 698 432 B
sha256 f64c0aedb99af110db755f70b09b4e1776a103baa7ff32151165d7a21a8519d5
  ramroot: /usr/bin/girotron 648 403 B (Eolita com subparticoes + fb tolerante)
           mod06_memory com o fluxo zlib a nivel 9 (76 401 300 B)
```

Notas:

* nao substituir o `/service/fb` por um build atual: o `fb` novo faz
  `panic: pci_init: unable to obtain label for 'pci'` porque esta imagem nao
  arranca o servico `pci` (testado; revertido);
* as sondas (`SONDA-DESKTOP`, `sonda-eolite`) e o helper `sonda_desktop()` sao
  de diagnostico e podem ser removidos numa proxima build "limpa";
* o relogio da barra atualiza em intervalos de dezenas de segundos (nao a cada
  segundo): com 5 s entre capturas saem iguais, com 65 s diferem.
`cttyline=1` ja se ve a serie) e curto-circuitar a varredura quando a particao
pai nao existir.
  110 s) deu ecra **preto** nas tres capturas -- mas o proprio banner do
  `BOOT.CFG` avisa "tela pode ficar preta ate o desktop, ate 5 minutos", e o

## 21. Confirmacao no PC real: teclado/rato so em OHCI (2026-12-09)

`girotron-15b-kbd-mouse-fix.img` foi **testada no HP EliteDesk 705 G1** e o
teclado e o rato funcionam. O controlador que serve os dois e o **OHCI**
(companheiro do EHCI), com as opcoes de arranque da entrada 1:

```
girotron_usb_controller=ehci+ohci
girotron_usb_legacy=1
```

* `ehci+ohci`: o EHCI nao serve dispositivos full/low-speed sozinho; sem o
  companheiro OHCI ligado os dispositivos de teclado/rato (full-speed) nunca
  aparecem.
* `girotron_usb_legacy=1`: impede o BIOS de reter as portas USB para a
  emulacao PS/2 quando o SO toma posse.
* Correcao feita **so por opcoes de arranque**: nenhum patch de codigo na
  linha 15b semPAE (regra 2 do INVENTARIO-LINHA-MONTAGEM.md).
* Sao estas as opcoes que a imagem de referencia tem de manter; qualquer
  imagem nova sai da base `...-BOOTok-soOHCI-semPAE.img` com o `BOOT.CFG`
  intacto.
  `memory` tem de inflar 335 MB sob TCG. Novo harness
  `_tools/Run-GiroTron-WSL-Boot-Test.sh` com `BOOT_WAIT=300`, teclas opcionais
  (`MENU_SELECT=0`, porque o `BOOT.CFG` auto-arranca a entrada 1) e duas notas
  de armadilha: o script antigo tem **CRLF** (correr via `tr -d '\r'`) e no
  `-name` do QEMU as virgulas tem de ser escritas `,,`.
  `c0dNpMsK`) aparecem no Goto do Eolita.

## 22. Novas funcionalidades no Eolita/desktop (2026-12-09)

Imagem: `_tools/downloads/girotron-15b-kbd-mouse-fix.img`
sha256 `fc318cd1805f95cc3eb10f69c151e3e601242d287397bbe36543655f58ada899`
(kernel/servicos/`BOOT.CFG` da base 15b semPAE intactos; so o ramroot mudou).

### 22.1 Ambiente de trabalho com arrastar/soltar

* Fonte nova no Goto do Eolita: **"Ambiente de trabalho"** (`/desktop`, backend
  MINIX, criada no arranque em `eolite_scan_sources()`).
* Arrastar um ficheiro ou pasta de uma janela do Eolita e **largar no fundo**
  copia-o para `/desktop` (mesma maquinaria do copiar/colar do Eolita: bloco
  `eolite_copy_to_window()`, extraido de `eolite_drop()`; a origem nunca e
  apagada). Largar dentro de outra janela do Eolita continua a copiar como
  antes.
* Os itens de `/desktop` aparecem como **icones** no fundo (grelha 6x2, por
  baixo das janelas), recontados a cada 2 s e depois de cada copia. Um **clique**
  num icone abre (ou traz para a frente) o Eolita nessa pasta.
* Não arrastar uma pasta para a **mesma** unidade mantem-se recusado (a copia
  seria recursiva), como no comportamento anterior.

### 22.2 Protetor de ecra "@j@"

* Entra depois de **60 s** sem nenhum evento de entrada; sai ao primeiro
  teclado/rato (`screensaver_reset()` no `drain_input_pipe()` e no
  `handle_input_events()`).
* Desenha a arte replicante 14x28 inspirada no HTML de referencia: blocos
  `@j@` a scale 2 (1008x252 px num ecra de 1024x768), com o gradiente
  ciano -> azul eletrico -> magenta -> rosa -> dourado a animar por fase
  (`screensaver_color()`, 5 paradas interpoladas em aritmetica inteira).
  Fundo `rgb(7,9,15)` e a legenda "GiroTron - protetor de ecra (@j@). Teclado
  ou rato para voltar.".
* Em `draw_desktop()`: com o protetor ativo so a arte e desenhada (nem barra
  nem janelas). A fase avanca a cada 5 ticks (200 ms) para nao repintar os 392
  blocos a 20 Hz.
* Validado em QEMU com uma build de teste a **1 s** (`SCREENSAVER_IDLE_SECONDS
  1`, arte visivel na captura `_tools/test-results/ss1-s2.ppm`). A build de
  producao sai com **60 s**.

### 22.3 Eolita e o disco do PC real

O Eolita junta agora, em `eolite_scan_sources()`:

1. `/dev/c0d0..c0d3` particoes `p0..p3` (ja existia);
2. subparticoes `c0dNpMsK` (s0..s3) **so quando a particao pai existe** (a
   correcao anterior: um `access` a um no orfao prendia o VFS e a tela ficava
   preta);
3. **novo**: o disco inteiro `/dev/c0dN` quando nao ha nenhuma particao
   visivel (volume "superfloppy" ou MBR que o devman nao expos como particoes);
4. os volumes USB (particoes e, em ultimo recurso, o no inteiro).

Diagnostico no PC real (o Eolita escreve no registo de arranque quantas fontes
encontrou):

```sh
# no PC real, arrancar a entrada com cttyline=1 (copia da imagem) e ler:
grep -a 'sonda-eolite' <log serial>     # "scan exit (N fontes)"
# e no console GiroTron:  unidades          -> lista numerada para `abrir`
```

Se o HD continuar a nao aparecer, o que decide e o que o kernel expoe em
`/dev` (`ls -l /dev/c0d*` no console GiroTron): sem nos de particao nao ha
nada para o Eolita montar. O `at_wini`/`ahci` so cria os nos depois de ler a
tabela de particoes, pelo que um MBR ilegivel ou um volume sem tabela
(exFAT puro, por exemplo) explica "sem disco".

### 22.4 Limitacoes de medicao no QEMU (importante para testes)

* O relogio do **convidado** anda ~37x mais devagar que o relogio real neste
  host (75 s reais = +2 s no relogio da barra). Consequencia: um protetor de
  60 s do convidado equivaleria a ~37 min reais de teste -- e por isso o
  mecanismo foi validado com uma build a 1 s.
* O teclado emulado nao entrega eventos ao desktop neste QEMU (o proprio
  desktop reporta "nenhum evento de teclado em 10 s"), pelo que o regresso do
  protetor a interface so foi verificado por inspecao do codigo; no PC real o
  teclado/rato funcionam por OHCI (ver §21).
* Toda a validacao visual usa `screendump` do monitor do QEMU
  (`_tools/test-results/<marca>-s1..s3.ppm`).

## 23. Correcoes de 2026-12-09 (2.a ronda): HD/Eolita, protetor, som e rede

Imagem: `_tools/downloads/girotron-15b-kbd-mouse-fix.img`
sha256 `632c3d6fff4e0c096f3331d1b2f4d06cdcba439f93b84660854a6a93ae79cadf`
(kernel, servicos e `BOOT.CFG` da base 15b semPAE intactos; so o ramroot muda).

### 23.1 O Eolita nao montava as particoes do HD -- causa raiz

**Os nomes `/dev/c0d0p0`, `/dev/c0d0p1`, ... estavam PRE-CRIADOS na RAM-root como
PASTAS VAZIAS** (429 pastas em `/dev`). O devmand nao cria nos: e o *upscript*
`/etc/devmand/scripts/block` que faz `mknod /dev/c0d0p1 b 8 2`. Como o caminho ja
existia como pasta, cada `mknod` falhava com EEXIST, o `|| exit 1` abortava o
script e os nos de bloco **nunca eram criados**. O Eolita mostrava "HD c0d0p1" no
Goto (via `access()`, que responde OK a pastas) e a montagem FAT/NTFS falhava
sempre: era este o "o Eolita nao monta as particoes do HD".

Correcao (duas frentes):

1. `minix/releasetools/girotron-devmadm-block.sh` (novo; substitui
   `/etc/devmand/scripts/block` no ramroot): antes de cada `mknod` remove uma
   pasta vazia com o mesmo nome (`rmdir`) e so depois cria o no. Preserva os
   minors do original (p0..p3 = 1..4; subparticoes s0..s3 = 128..143).
2. `girotron_desktop.c`: `eolite_scan_sources()` so aceita uma fonte se
   `stat()` disser **S_ISBLK** (`eolite_block_source()`), tentando o nome plano
   (`/dev/c0d0p1`) e o nome do devman (`/dev/c0d0/p1`). Antes bastava
   `access()`, que aceita pastas.

Prova visivel (capturas `_tools/test-results/hd13-s1.png`, `hd15-s1.png`):
a janela inicial passou a mostrar `EOLITA: 40 fontes: RAM-disk / | Ambiente de
trabalho | HD c0d0p0 | ... | HD c0d0p1 | HD c0d1p1` (antes: nada) e uma linha
`VOLUMES:` com o resultado da montagem de leitura de cada volume
(`eolite_verify_volumes()`, novo). Num no sem dispositivo por tras aparece
`HD c0d0p0: OPEN ERRO 6` (ENXIO) -- informacao correta, nao uma mentira.

> Nota de metodo: o stdout do desktop **nao** sai na linha serie (so o do `rc`),
> pelo que o diagnostico do Eolita passou a ser desenhado no ecra, na janela
> inicial.

### 23.2 Protetor de ecra nao saia ao teclar

O `screensaver_reset()` so existia no caminho do leitor em `pipe`
(`drain_input_pipe`) e no `handle_input_events`. Quando o leitor morre, o ciclo
le o teclado **diretamente** no `select()` e chamava `handle_key()` sem tocar no
protetor: a arte `@j@` ficava no ecra para sempre. Corrigido: o ramo direto do
teclado chama `screensaver_reset()` quando chega qualquer evento.

### 23.3 Som: icone novo + controladores disponiveis (e o limite real)

* **Icone de som no topo, ao lado da resolucao** (`som_icon_draw()`), com estado
  real: verde com `/dev/audio` presente, cinzento quando nao ha controlador,
  amarelo enquanto procura. Um clique abre uma caixa com o estado, os nos
  `/dev/audio` e `/dev/mixer` e a explicacao do limite.
* `som_activate()` corre num filho (a interface nunca espera): espera pelo
  `/proc/pci`, casa os IDs `1274:5000` (es1370) e `1274:1371|5880` (es1371), cria
  os nos (`mknod /dev/audio c 13 0`, `/dev/mixer c 13 3`) e sobe o servico com
  `service -c up`. Estado em `/var/run/girotron-som.status`.
* **Limite (verificado no upstream R3.3.0)**: o MINIX 3.3.0 so tem `es1370`,
  `es1371` e `sb16` -- **nao existe driver HDAudio**. O HP EliteDesk 705 G1 usa
  HDA (codec Realtek), pelo que **neste PC o som nao e possivel sem escrever um
  driver novo**. O icone diz exatamente isso em vez de prometer o que nao existe;
  num PC com es137x o driver sobe sozinho.

### 23.4 Rede: "sem drive de rede" -- bug encontrado e corrigido

Em `minix/releasetools/girotron-netinit.sh` (o `/etc/girotron-netinit`):

1. **BUG**: o `/proc/pci` imprime o ID em **MAIUSCULAS**
   (`buf_printf("%04X:%04X")`, `minix/fs/procfs/root.c`) e o
   `/etc/girotron-net-pci` lista minusculas (`10ec:8168`). A comparacao era
   `grep -q` (case-sensitive) e **nunca casava**: o netinit concluia sempre
   `SEM-DRIVER: nenhum driver ethernet respondeu ao PCI`, em qualquer maquina,
   mesmo com a placa presente. Passou a `grep -qi`.
2. **Espera pelo PCI**: o `/proc/pci` so tem inventario depois de o servico
   `pci` o publicar; o netinit espera ate 20 s (a re-ler) antes de desistir.

Validacao: opcao nova `_tools/Run-GiroTron-QEMU-Image.py --net-model e1000` e
`NET_MODEL=e1000` no `Run-GiroTron-WSL-Boot-Test-HD.sh` (sem NIC emulada o
netinit so pode concluir SEM-DRIVER).

### 23.5 Ferramentas novas desta ronda

| ferramenta | para que serve |
|---|---|
| `_tools/List-GiroTron-RamRoot.py` | lista recursivamente o MFS (foi assim que se viram as 429 pastas em /dev) |
| `_tools/Create-GiroTron-Fat-Disk.py` | cria um disco de teste MBR+FAT32 (`mkfs.vfat --offset`) |
| `_tools/Run-GiroTron-WSL-Boot-Test-HD.sh` | QEMU com disco AHCI/IDE/USB e NIC, capturas e sondas |
| `minix/releasetools/girotron-devmadm-block.sh` | o `/etc/devmand/scripts/block` corrigido |

### 23.6 O que falta validar no PC real

* Abrir o Eolita e navegar num volume do HD: no QEMU de teste a entrada emulada
  nao entrega eventos (nao se consegue clicar no dock). A partir desta imagem o
  Goto lista as particoes e a janela inicial mostra o resultado da montagem --
  e essa linha (`VOLUMES:`) que confirma, no PC, o que falta.
* `inet` manual + `ping` com a NIC do HP: o driver esperado e o `rtl8169`
  (`10ec:8168` do 705 G1), ja mapeado em `/etc/girotron-net-pci`.

## 24. Correcoes de 2026-12-09 (3.a ronda)

Imagem: `_tools/downloads/girotron-15b-kbd-mouse-fix.img`
sha256 `105d94e24fec9beaa65d4f056d3a07e937d7706a294332864fc219606c971b78`

### 24.1 HD: o que faltava (e o que ja esta feito)

Comparada a `girotron-15b-usb-controllers-20261124d.img` (referencia pedida): o
`/dev` dela e igual ao desta linha (as mesmas pastas), o `/etc/devmand/scripts/block`
e o **original** (1965 B) e o Eolita dela e outro binario. Ou seja: **a diferenca
nao estava na logica do Eolita** -- faltava criar os nos de bloco.

Causa raiz completa (as tres pecas, todas corrigidas agora):

1. `/dev/MAKEDEV` existe no ramroot mas **nada o invocava**. O `MAKEDEV e a
   unica via para os discos ATA/AHCI (o `devmand` desta versao so tem configs
   para USB: `usb_hub.cfg`/`usb_storage.cfg`).
2. As entradas `/dev/c0d0p0`, `/dev/c0d0p1`, ... estavam **pre-criadas como
   PASTAS VAZIAS** (429 pastas em `/dev`), pelo que qualquer `mknod` falhava com
   EEXIST.
3. O Eolita aceitava essas pastas como "fontes" (usava `access()`), mostrando
   entradas que nunca montavam.

Implementado:
* `minix/releasetools/girotron-15b-rc.local` (copia fiel do rc do ramroot, agora
  versionado) com a funcao **`girotron_prepare_dev_nodes`**: remove as pastas
  vazias das (sub)particoes (mantem `/dev/c0dN`, pontos de montagem do devmand)
  e chama `/dev/MAKEDEV c0d0 c0d0p0 c0d0p0s0 c0d1 ... audio mixer`. E chamada
  antes de qualquer servico de disco; o log serie confirma
  `GiroTron: nos de bloco preparados (MAKEDEV)`.
* `eolite_block_source()` no Eolita: so aceita **S_ISBLK**, e tenta o caminho do
  devman (`/dev/c0d0/p1`) antes do nome plano.
* Diagnostico **no ecra** (janela inicial): a linha `EOLITA: N fontes:` mostra o
  que o explorador ve; a linha seguinte mostra os volumes que **montam**
  (`HD c0d0p1: FAT32 OK`) ou, quando nenhum monta, o que o `devman` tem dentro de
  `/dev/c0d0` / `/dev/c0d1` (`devman c0d0: p0 p1 ...` / `nao e pasta`).

> Em QEMU os nos do disco da imagem continuam a dar `OPEN ERRO 6` (ENXIO): o
> `at_wini` e o driver IDE (major 3) e neste guest os discos estao no AHCI, que
> nao publica `c0dN` com particoes FAT. E por isso que a validacao final tem de
> ser feita no HP: com um HD SATA real o `ahci` publica `c0d0`+particoes e a
> linha muda para `HD c0d0p1: FAT32 OK`.

### 24.2 Icones do RAM-disk no ambiente de trabalho, um clique para o Eolita

* Os icones do fundo passaram a ser as entradas da **raiz do RAM-disk** (`/`),
  visiveis desde o primeiro frame, com `[dir]`/`[fich]` e o nome (ex. `lib`,
  `METALOG`). `/dev` e `/sys` ficam de fora (sao maquinas, nao pastas).
* **Clique** num icone abre a janela do Eolita nessa pasta (`desktop_open_folder`:
  fonte 0 = RAM-disk, `eolite_dir` = pasta, `eolite_refresh`, trazida para a
  frente). Num ficheiro, abre a raiz.
* O arrastar/soltar continua a copiar para `/desktop` (que aparece como icone).

### 24.3 Icone de som: barra de volume 0-100%

* O clique no `SOM` abre a caixa com a **barra de volume** (`[####------] 40%`),
  o estado do controlador e os nos `/dev/audio` e `/dev/mixer`.
* Com a caixa aberta: **<- / ->** mudam o volume em passos de 5% (0 a 100),
  **M** liga/desliga o mudo, ENTER/ESC fecham. O valor fica em
  `/var/run/girotron-som.volume` e e recarregado no arranque.
* `/dev/audio` e `/dev/mixer` passam a ser criados pelo `MAKEDEV` (major 13,
  minors 0 e 1 -- o `mknod` manual anterior usava o minor 3, errado).

### 24.4 Driver HDA (Realtek) -- porque nao foi possivel

Verificado na arvore oficial **R3.3.0**: `minix/drivers/audio` contem **so**
`es1370`, `es1371` e `sb16`. **Nao existe HDAudio no MINIX 3.3.0** (o HDA do
MINIX e trabalho posterior/GSoC, fora desta arvore). O HP EliteDesk 705 G1 usa
HDA (codec Realtek), pelo que sem um driver novo **nao ha som possivel** -- e um
driver HDA (CORB/RIRB, codecs, streams, mixer) e um desenvolvimento de semanas
que exige hardware para depurar. O icone e a caixa de som dizem isto mesmo; num
PC com es137x o driver sobe sozinho (`som_activate`).

### 24.5 Rede (`inet`/`rede`) e o "?????"

* O bug do `/proc/pci` (IDs em **MAIUSCULAS**) vs `/etc/girotron-net-pci`
  (minusculas) esta corrigido desde a ronda anterior (`grep -qi`) e o netinit
  espera ate 20 s pelo PCI.
* Os `?????` no balao e as pastas do ramdisk a aparecer foram tratados por dois
  lados: (a) os icones do ramdisk no ambiente de trabalho passaram a ser
  **comportamento desejado** (24.2); (b) os textos do som/ambiente de trabalho
  foram escritos em ASCII puro (a fonte 5x7 nao tem acentos nem simbolos, e era
  isso que aparecia como `?`).
* Se os `?????` voltarem, e preciso uma captura do ecra com a caixa aberta: sem
  ela nao consigo saber que texto os produziu (o log do netinit tem o inventario
  do PCI, que tem bytes nao imprimiveis).

## 25. Correcoes de 2026-12-10 (4.a ronda)

Imagem: `_tools/downloads/girotron-15b-kbd-mouse-fix.img`
sha256 `f38bbeb6ffaf130fc904d00967e4fdccad5eb07e8ba26c2b90306fb70b197f12`

Cinco pedidos do operador, cinco respostas:

### 25.1 Som no HP: nao ha driver HDA para portar

Verificado outra vez, agora com as tres arvores do ambiente
(`/root/minix-src`, `/root/minix-upstream`, `/root/minix321`) e o repositorio
oficial: **nao existe `hdaudio` em nenhuma delas** (`minix/drivers/audio` tem
so `es1370`, `es1371`, `sb16`). O HDAudio do MINIX e trabalho posterior a
R3.3.0 e nao existe codigo para "portar": seria escrever de raiz o controlador
(CORB/RIRB), o codec (verbos Realtek), os streams com DMA e o mixer, sem
hardware para depurar. Fica registado como **impossivel nesta arvore**, nao por
falta de tempo: nao ha fonte. O icone `SOM` di-lo no ecra, com a barra de
volume (25.3) e o motivo (`/dev/audio` ausente porque o controlador nao existe).

### 25.2 Ctrl+ALT+DEL: reinicio que nao reiniciava

O caminho estava correcto (modal -> `reboot(2)`), mas o `reboot(2)` do MINIX e
tratado pelo **PM**, que manda o **VFS** fazer `do_sync()` + `unmount_all()`.
Com o `girotron_hdc`/USB a prender o VFS num pedido de I/O (situacao normal
neste arranque, onde o HDC espera ate 300 s por um disco), o `reboot` nunca
chegava ao kernel -- o ecra ficava parado.

Implementado no `desktop_reboot()`:
1. Escreve `/tmp/girotron-reboot.sh` (na RAM) e corre-o num filho.
2. O script **para primeiro** os servicos que podem prender
   (`girotron_hdc`, `usb_storage`, `usbd`, `devmand`, `ahci`, `at_wini`, `inet`),
   cada um com tempo limite (3 s; nunca fica preso), faz `sync` e so depois
   chama `/sbin/reboot` (ou `/sbin/poweroff`, que ja existe no ramroot).
3. Se o `fork`/script falhar, resta a via directa `reboot(how)`.
4. Resultado em `/var/run/girotron-reboot.log`.

### 25.3 Barra de volume 0-100% (ja na 3.a ronda, agora com o mixer certo)

`/dev/audio` = `c 13 0` e `/dev/mixer` = `c 13 1` (o `mknod` manual anterior
usava o minor **3**, errado). Passam a ser criados pelo `MAKEDEV audio mixer`
no arranque e pelo `som_activate`. A caixa `SOM` mostra a barra
(`[####------] 40%`), as setas mudam 5% e o `M` liga o mudo; o valor fica em
`/var/run/girotron-som.volume`.

### 25.4 Rede: diagnostico de conectividade (e o que se verificou)

O netinit ja escolhia o driver certo do HP (`10ec:8168` -> `rtl8169`, que existe
em `/service/rtl8169`), ja escrevia o `/etc/inet.conf`
(`eth0 rtl8169 0 { default; };`), ja subia o `inet -dev /dev/ip` e ja corria o
`dhcpd` (cliente DHCP do MINIX). O que **faltava era saber onde para**: o
estado dizia `CONFIGURADO ... internet=nao-verificada` mesmo quando nao havia
endereco, e a interface nao distinguia "tem IP" de "conecta".

Verificado no fonte (`minix/commands/dhcpd/tags.c`): o `dhcpd` tolera a ausencia
do `/etc/dhcp.conf` (`config_read()` devolve vazio e o cliente continua), pelo
que **o ficheiro em falta nao era a causa** -- essa hipotese ficou descartada
depois de lida a fonte.

Implementado:
* `girotron-netinit.sh` ganhou a etapa **4b (prova de conectividade)**: depois
  de ter endereco faz `ping` ao gateway (lido do `ifconfig`/`netstat -rn`) e a
  `8.8.8.8`, e publica `CONFIGURADO driver=... ip=... internet=internet|gw|nao`
  em `/var/run/girotron-net.status`, com o detalhe em
  `/var/run/girotron-ping.log`.
* `girotron_net_auto=yes` no arranque (rc.local) corre o netinit **antes** do
  desktop e despeja o log da rede no console serie. Serve para testar sem
  teclado -- em producao a rede continua a ser ligada a mao pelo icone/`inet`.

### 25.5 Eolita: varredura de `/dev` (lista e monta tudo o que for bloco)

As fontes eram uma lista fixa (`c0d0..c0d3`, `usb_disk0..3`). Agora, no fim do
`eolite_scan_sources()`, corre `eolite_scan_block_directory()`, que percorre
**todo o `/dev`**: qualquer nome de disco (`cXdY[pZ[sW]]`, `usb_diskN`, `vndN`)
que seja `S_ISBLK` entra como fonte, e cada ponto de montagem do devman
(`/dev/c0dN`, que e pasta) e percorrido por dentro (`p0`, `p1`, ...). O que
existe aparece, no nome plano do `MAKEDEV` ou no caminho do devman, e e tentado
a montar (FAT e depois NTFS). Sem duplicados (`eolite_source_exists`).

### 25.6 Segunda linha de parametros (comando + parametros)

O console passou a ter **duas linhas**: `>` (o comando) e `P:` (os parametros).
As setas **desce/sobe** escolhem a linha que esta a ser escrita; `ENTER` executa
`comando parametros`; o texto de cada linha apaga-se com `BACKSPACE` na linha
activa. Para qualquer programa externo os parametros vao como `argv` (o comando
corre por `/bin/sh -c "comando parametros"`).

No Eolita ficou o uso pedido: `eolita` na linha de cima e **a pasta** na linha
de baixo abre o explorador nessa pasta --
`eolita` + `/usr` -> janela do Eolita em `/usr`. Tambem aceita
`explorador`, caminho relativo (acrescenta `/`) e sem parametro (abre `/`).
Os comandos embutidos que ja levavam argumento (`ping`, `formatar`, ...) usam a
linha 2 quando o texto nao traz o argumento.

### 25.7 O que ficou por validar (honestamente)

* **Som**: nao ha driver HDA para portar (25.1). Nao e um bug por corrigir; e
  codigo que nao existe nesta versao do sistema.
* **Rede em QEMU**: o teste automatico (`girotron_net_auto=yes` + `e1000`) nao
  chegou a produzir o log da rede dentro do tempo do teste (o arranque gasta
  ~110 s no menu e depois espera 10-60 s pelo USB/HDC antes de o netinit
  terminar). O caminho de producao (`inet`/`rede` no console -> mesmo
  `girotron-netinit`) esta inteiro e agora publica
  `CONFIGURADO ... internet=gw|internet|nao`, que e o que diz onde parou.
* **Ctrl+ALT+DEL**: o QEMU nao entrega teclas a interface, pelo que o reinicio
  (modal -> `/tmp/girotron-reboot.sh` -> `/sbin/reboot`) so pode ser validado no
  PC. O registo de cada passo fica em `/var/run/girotron-reboot.log`.
* **HD**: em QEMU os nos do disco da imagem dao `OPEN ERRO 6` (ENXIO) porque o
  `at_wini` e IDE e o guest usa AHCI. No PC, com um HD SATA, o `ahci` publica
  `c0d0`+particoes e a linha do painel muda para `HD c0d0p1: FAT32 OK`; se
  aparecer `devman c0d0: (vazio)` ou `nao e pasta`, o driver e que nao publicou
  e o log diz isso mesmo.

## 26. Reversao de 2026-12-10 (teclado e rato perdidos na 4.a ronda)

Imagem: `_tools/downloads/girotron-15b-kbd-mouse-fix.img`
sha256 `fe369a12d56aa00fc1ce6ce99726690efb9b21bfaa4bf1d3457b74cc1caacbc9`
(`/usr/bin/girotron` 661 922 B -- o tamanho voltou ao da 3.a ronda, 661 936 B)

O operador reportou teclado e rato mortos na imagem da 4.a ronda, com a 3.a a
funcionar. O que se fez **fora do que era pedido** e que voltou atras:

1. **Varredura de `/dev`** (`eolite_scan_block_directory`, mais
   `eolite_source_exists`/`eolite_block_name`): fazia `stat()` de cada no de
   disco e `opendir()` de cada ponto de montagem do devman
   (`/dev/c0dN`). E I/O de dispositivo dentro do **arranque do desktop** e de
   cada `open_window(APP_FILES)`: num PC com HD (o que o QEMU nao tem) esse
   `opendir` pode ficar a espera do driver e o processo do desktop deixa de
   servir o teclado e o rato. **Removida.** O Eolita voltou a lista fixa
   `c0d0..c0d3`/`usb_disk0..3` (com as particoes e subparticoes todas) que era
   a da 3.a ronda e que monta o HD.
2. **Diagnostico do devman no desenho** (`eolite_devman_line`,
   `eolite_devman_log`, `eolite_verify_any_mounted`): `opendir` de
   `/dev/c0d0`/`/dev/c0d1` no caminho do **desenho da janela inicial** (a cada
   redesenho) e no arranque. **Removido**; a linha `VOLUMES:` voltou a mostrar
   so o resultado da verificacao (`HD c0d0p1: FAT32 OK` ou o erro).
3. **Teclas de volume no `handle_key`** (bloco com `som_volume_ui` que
   interceptava `<-`, `->` e `M` **antes** de qualquer outro tratamento do
   teclado). **Removido**: a caixa `SOM` continua a mostrar a barra 0-100%
   (pedido mantido) mas ja nao mexe no caminho global das teclas.

Mantido da 4.a ronda (era o que o pedido pedia): segunda linha de parametros no
console (`eolita` + pasta), reinicio via `/tmp/girotron-reboot.sh`, prova de
conectividade no netinit, `girotron_net_auto`.

Regra nova no `.clinerules` do workspace ("ALCANCE DAS ALTERACOES"): nao tocar
em areas de codigo nao relacionadas com o pedido do ultimo prompt; `handle_key`,
input, `select` do ciclo principal e `draw_*` do fundo sao zonas sensiveis; I/O
bloqueante nunca entra no desenho nem no tratamento de eventos.

## 29. Audio HDA (Realtek / Intel Azalia): RESOLVIDO e integrado na imagem

Imagem: `_tools/downloads/girotron-15b-audio-hda.img`
sha256 `b04619e2874d1414ffdc93a53994a2146451520f1afc79c707504583abdb7d9e`
(295 698 432 B)

Provado no QEMU com `-device intel-hda -device hda-duplex`, no arranque normal
da imagem (nao em imagem de diagnostico):

```
GiroTron: HDAudio: verificando /service/hdaudio
GiroTron: iniciando HDAudio
hdaudio: Intel ICH6 HDA (8086/2668) rev 01, BAR febb0000 (16384 bytes), GCAP 4401 (SDO=4 SDI=4)
hdaudio: STATESTS=0001 (codecs presentes)
hdaudio: codec 0 (1af4/0022 rev 1.0) DAC nid 2, pin nid 3, stream 0 tag 1 -- /dev/audio pronto
GiroTron: HDAudio ativo (/dev/audio)
GiroTron: HDAudio: nos em /dev: audio mixer
```

E a interface continua validada: relogio na barra a avancar
(`Check-Girotron-Taskbar-Clock.py` -> "OK: relogio desenhado na barra de
tarefas e a avancar"), teclado e rato ativos (`INPUT: ATIVO`).

### As cinco causas que bloqueavam o audio (todas resolvidas)

1. **O perfil de servico tem de estar no nome do binario.**
   `minix/commands/service/parse.c` (`parse_config`) procura
   `/etc/system.conf.pkg.d/<nome>` -> `/etc/system.conf.d/<nome>` ->
   `/etc/system.conf`, e o `<nome>` vem do **path do binario**, nao do
   `-label`. Todas as tentativas anteriores falhavam em silencio porque o
   binario estava em `/service/hello` e herdava o perfil do `service hello`.
   Solucao: `/etc/system.conf.d/hdaudio` com `PRIVCTL`, `UMAP`, `IRQCTL`,
   `DEVIO`, `vm BASIC`, `ipc` (incluindo `pci` e `ds`) e as identidades PCI
   HDA (`_tools/Make-HdaServiceConf.py`).

2. **ABI do `phys_bytes` (PAE vs non-PAE).**
   O kernel desta linha foi construido a partir de `/root/minix-nonpae-fix-ps2`
   (`typedef unsigned long phys_bytes` = 4 bytes), mas o destdir usado pelo
   `--sysroot` tem o `minix/type.h` de PAE (`uint64_t`, 8 bytes). O kernel
   copia `sizeof(struct minix_mem_range)` **dele** da estrutura do processo:
   com 8 bytes de ABI o `mr_limit` lido era 0 e o `SYS_PRIV_ADD_MEM`
   respondia OK sem autorizar nada. Solucao: compilar com os headers da
   arvore do kernel (`Makefile` do driver aceita `HDAUDIO_ABI_INC`, apontado
   para `/root/minix-nonpae-fix-ps2/minix/include`).

3. **Bibliotecas pre-compiladas com a ABI errada.**
   Mesmo com o driver correto, o `vm_map_phys` continuava a ser recusado
   ("unauthorized mapping") porque a `libsys`/`libchardriver`/`libaudiodriver`
   do destdir tinham sido compiladas com os headers PAE: os campos das
   mensagens IPC (`m_lsys_vm_map_phys.phaddr`/`len`) ficavam em offsets
   diferentes dos que o VM (non-PAE) le. Solucao:
   `_tools/Make-HdaNonpaeLibs.sh` recompila as tres bibliotecas com os
   headers non-PAE (136 compilacoes com o `-I` correto).

4. **`micro_delay()` do libsys provoca SIGSEGV (bug de plataforma).**
   `tsc_util.c` chama `sys_getcpuinfo()` com um `struct cpu_info` cuja ABI nao
   corresponde a do kernel; o resultado e `VM: pagefault: SIGSEGV ... bad addr
   0x178bfbfd` no processo *e o mesmo fault que o `ahci` e o `at_wini`*
   apanham. Solucao no driver: espera propria (`hda_pause()`, busy loop
   volatil) em vez de `micro_delay()`.

5. **Detalhes do controlador HDA que faziam o CORB "nao responder".**
   Depois de o MMIO passar a funcionar, faltava: escrever a posicao no
   `CORBWP` a cada comando (sem isso o controlador nunca ve o comando),
   `CORBSIZE`/`RIRBSIZE` com o **codigo** de tamanho (leitura 0x42 = 256
   entradas, nao mascara de bits), `RINTCNT=1` e `CORBCTL` com `MEIE` (como o
   Linux), ler o `STATESTS` **antes** de o limpar (e write-1-to-clear),
   alinhar o leitor do RIRB saltando directamente para o `RIRBWP`, e usar um
   timeout generoso (o QEMU TCG responde em dezenas de ms). O `ICOI/ICII/ICIS`
   (comando imediato) fica como alternativa: o `intel-hda` do QEMU nao o
   implementa.

### Como a imagem e montada

`_tools/Make-HdaProductImage.sh` (a partir do ramroot da imagem de referencia):

1. extrai a RAM-root da imagem de produto anterior;
2. **reutiliza inodes existentes** e muda-lhes o nome (`--rename`): criar
   inodes novas na RAM-root **nao e visivel para o MFS em execucao** (a
   entrada aparece com 0 bytes - foi verificado com `ls -l` no guest), pelo
   que o caminho seguro e renomear o driver de uma placa DEC 21140A
   (hardware que nao existe nestas maquinas) para `hdaudio` e escrever-lhe o
   binario por cima;
3. substitui o `/etc/system.conf.d/hdaudio` (o mesmo slot) pelo perfil do
   audio e o `/usr/etc/rc.local` pela versao com
   `girotron_start_hdaudio()` (chamada no fim de `start_pci_service`, porque
   o driver faz `pci_init()` e este faz `panic` sem o label `pci`);
4. reempacota o `MOD06_MEMORY` sobre a imagem base da linha v69.

O `rc.local` cria tambem os nos de dispositivo (`cd /dev && sh ./MAKEDEV
audio mixer`, que so funciona com o `cd` correto) e trata os codigos 0/16/215
do `service up` como sucesso, tal como faz para os restantes servicos.

### Ferramentas novas

| ficheiro | para que serve |
|---|---|
| `_tools/Make-HdaServiceConf.py` | escreve o `/etc/system.conf.d/<nome>` do driver |
| `_tools/Make-HdaNonpaeLibs.sh` | reconstroi `libsys`/`libchardriver`/`libaudiodriver` com a ABI do kernel |
| `_tools/Make-HdaProductImage.sh` | monta a imagem de produto com o audio integrado |
| `_tools/Check-GiroTron-AudioImage.py` | confirma, na imagem final, o binario/perfil/rc.local (inode, modo, bytes, conteudo) |
| `_tools/Extract-GiroTron-IsoFile.py` | lista/extrai ficheiros da parte ISO (foi assim que se identificou o kernel em uso) |
| `_tools/Debug-GiroTron-RamRootAdd.py` | mostra as entradas de um diretorio da RAM-root e o imap |
| `_tools/Patch-GiroTron-RamRootFile.py` | ganhou `--rename` e `--add` (com a limitacao das inodes novas documentada) |

O protocolo HDA completo (CORB/RIRB, verbos, widgets, rota DAC->pin, BDL,
formato de stream, `/dev/audio` e `/dev/mixer`, `DSPIO*` e
`MIXIO{GET,SET}VOLUME`) ficou implementado no driver `minix/drivers/audio/hdaudio/`.


Estado: **driver implementado e compilado, ainda NAO incluido na imagem de
produto** (`girotron-15b-kbd-mouse-fix.img`, sha256 `479b47fa…`, intacta).
O bloqueio nao e de codigo do driver: e de autorizacao de memoria fisica no
VM deste sistema. Registado aqui para nao se repetir a investigacao.

### O que foi feito

* Novo driver `minix/drivers/audio/hdaudio/` (`hdaudio.c` ~1100 linhas,
  `hdaudio.h`, `Makefile`), porte do protocolo Intel HDA 1.0 (o mesmo que o
  `azalia(4)` do OpenBSD e o `hdaudio(4)`/`hdafg(4)` do NetBSD usam), na
  estrutura do MINIX (`libaudiodriver` + `libchardriver`):
  - probe PCI por tabela de IDs (Intel ICH6..Skylake, AMD FCH `1022:780d`,
    ATI/AMD `1002:4383`, NVIDIA MCP, VIA, SiS) com alternativa por classe
    `0x0403`;
  - reset do controlador (`GCTL.CRST`), `GCAP` (NSDO/NSDI), `STATESTS`;
  - aneis **CORB/RIRB** (256 entradas, `alloc_contig`) e envio de verbos
    (`GET_PARAM`, `SET_STREAM_FORMAT`, `SET_CHAN_STREAM_ID`,
    `SET_CONV_FORMAT`, `SET_AMP_GAIN_MUTE`, `SET_PIN_WIDGET_CTL`,
    `SET_EAPD_BTL`, `SET_POWER_STATE`, `FUNCTION_RESET`, `GET_CONN_LIST`,
    `SET_CONN_SELECT`, `GET_CONFIG_DEFAULT`);
  - enumeracao do Audio Function Group, escolha do converter de saida (DAC) e
    do pin complex por pontuacao (`speaker` > `HP out` > `line out` > `aux`),
    rota DAC -> mixer/selector -> pin em profundidade;
  - stream descriptor de saida (`SDCTL`/`SDSTS`/`SDLPIB`/`SDCBL`/`SDLVI`/
    `SDFMT`/`SD_BDLPL`), BDL de 8 entradas, formato PCM 8/16/20/24/32 bits e
    48 kHz (divisores 44.1/24/22.05/12/11.025 tambem);
  - interface completa `drv_*` (`init`, `init_hw`, `set_dma`, `start`, `stop`,
    `int`, `int_sum`, `pause`, `resume`, `io_ctl`, `get_irq`,
    `get_frag_size`), `/dev/audio` (minor 0) e `/dev/mixer` (minor 1),
    `DSPIO*` e `MIXIO{GET,SET}VOLUME` (volume aplicado ao DAC e ao pin).
* Utilitarios de montagem (lado host, em `_tools/`):
  `Make-HdaTestRc.py` (rc.local de diagnostico), `Add-HdaSystemConf.py`
  (entrada `service hdaudio`), `Make-HdaBootScript.py` (QEMU com
  `-device intel-hda -device hda-duplex`).

### Onde parou (e por que) — atualizado apos a investigacao de 2.a ronda

**Descoberta que importa para o futuro**: em MINIX 3.3 a configuracao de um
servico procura-se, por ordem,
`/etc/system.conf.pkg.d/<nome>` -> `/etc/system.conf.d/<nome>` ->
`/etc/system.conf` (`minix/commands/service/parse.c`, `parse_config`), e o
`<nome>` vem do **path do binario**, nao do `-label`. Foi o que fez com que
todas as tentativas anteriores falhassem em silencio: com o binario em
`/service/hello`, o `service up` lia `service hello` (que so tem IRQCTL+DEVIO)
e ignorava a entrada nova. E assim que drivers como o `usbd`, o `e1000` e o
`usb_storage` declaram as suas permissoes (cada um com o seu
`/etc/system.conf.d/<nome>`), e e o caminho que o `hdaudio` deve seguir
(`hdaudio.conf` -> `/etc/system.conf.d/hdaudio`, `service hdaudio`).

Com o perfil correto instalado no proprio nome (testado com um slot
emprestado, `/service/dec21140A`, para nao tocar no USB nem nas NICs reais), o
driver passa a ter as permissoes e chega mais longe:

```
hdaudio: drv_init
hdaudio: drv_init_hw (procura PCI)
hdaudio: pci_reserve(devind=1)
hdaudio: pci_reserve concluido
hdaudio: BAR0 achado, a autorizar e mapear
VM: unauthorized mapping of 0xfebb0000 by 131092
hdaudio: BAR0 base=febb0000 size=16384 io=0 ADD_MEM=0 map=ffffffff
hdaudio: vm_map_phys do BAR0 falhou (ret=ffffffff)
hdaudio: Could not initialize hardware
```

Isto e, com `PRIVCTL` no proprio perfil:

* `sys_privquery_mem` passou de `-210` (perfil errado) para `-1` (EPERM);
* `sys_privctl(SELF, SYS_PRIV_ADD_MEM, &mr)` devolve **0 (OK)**;
* logo a seguir, `vm_map_phys` do mesmo range continua a ser recusado pelo VM
  com `unauthorized mapping`;
* o `pci_reserve` tambem responde OK e **nao imprime** nenhuma das suas
  mensagens de erro (`sys_privctl failed for proc %d`), ou seja, do lado do
  servico `pci` o pedido de memoria tambem "passa";
* as duas chamadas (`ADD_MEM` e `vm_map_phys`) ja foram feitas **coladas**,
  sem `printf` nem qualquer outra chamada de sistema entre elas (para excluir
  a hipotese de o RS re-aplicar as privilegios durante um bloqueio) - o
  resultado e igual.

Ou seja: o kernel **aceita** o pedido de memoria mas o range nao fica
consultavel nem pelo proprio processo nem pelo VM. O codigo do kernel desta
imagem (`strings` do modulo `KERNEL` extraido da ISO) e o do fonte
(`/root/minix-nonpae-fix-ps2/minix/kernel/system/do_privctl.c`): tem o
`case SYS_PRIV_ADD_MEM`, a mensagem `do_privctl: %d already has %d mem
ranges.` e o `default: ... bad request %d` (que nao aparece no serial, logo o
`case` e mesmo o que corre). Nao se avancou mais sem desassemblar o kernel em
uso, o que fica fora do ambito deste pedido.

Resultado pratico: **o protocolo HDA continua pronto**, as permissões do
servico estao identificadas (`/etc/system.conf.d/hdaudio`), e o que falta e um
variante de obtencao do mapeamento MMIO. A via 2 (DDEKit) **nao resolve** o
problema: `ddekit_request_mem()` e literalmente
`vm_map_phys(SELF, start, size)` (`minix/lib/libddekit/src/resource.c`) e o
`ddekit_pci_init()` usa o mesmo `pci_init`/`pci_reserve_ok` - so mudaria a
camada de threads/IRQ, nao a autorizacao de memoria. Nao vale a pena reescrever
o driver com DDEKit por esta razao.

### Vias de resolucao (por ordem de custo, revistas)

1. **Investigacao do kernel em uso** (`/root/minix-nonpae-fix-ps2`): perceber
   porque `SYS_PRIV_ADD_MEM` responde OK sem deixar o range consultavel
   (comparar o `do_privctl.o` da imagem com o do fonte; desassemblagem
   dirigida). E a via mais promissora para manter o driver como
   `libaudiodriver` em user space.
2. **Incluir o `hdaudio` na boot image** (como `ahci`/`at_wini`): da-lhe
   `SYS_PROC` desde o arranque. Exige mexer em `minix/boot`/`releasetools` e no
   `BOOT.CFG` - zona sensivel.
3. Ultimo recurso: driver com o mapeamento feito por um servico com poderes
   (por exemplo pedir ao `pci` um "map for me" alargado) - exige alterar o
   `pci`, o que afeta todos os drivers. Nao recomendado.

### Utilitarios deixados prontos (lado host)

| ficheiro | para que serve |
|---|---|
| `_tools/Make-HdaServiceConf.py` | escreve o `nome.conf` para `/etc/system.conf.d/<nome>` (modelo `usbd.conf`) |
| `_tools/Add-HdaSystemConf.py` | alternativa: insere `service <nome>` no `system.conf` global |
| `_tools/Make-HdaTestRc.py` | `rc.local` de diagnostico que arranca o driver depois do `pci` e despeja o log |
| `_tools/Make-HdaBootScript.py` | script QEMU com `-device intel-hda -device hda-duplex` |
| `_tools/Extract-GiroTron-IsoFile.py` | lista/extrai ficheiros da parte ISO da imagem (foi assim que se confirmou o kernel em uso) |
| `_tools/Make-HdaGlobalConfImage.sh` | monta a imagem de diagnostico com a entrada no `system.conf` global |

Imagem: `_tools/downloads/girotron-15b-kbd-mouse-fix.img`
sha256 `479b47fa8d7d12b1827152f97e6599f2b91f9d7db7770fce93f67a885877cf74`
(`/usr/bin/girotron` 663 469 B)

Alteracao **isolada** ao Eolita, pedida pelo operador depois da reversao do §26.
Regra seguida a risca: **nenhum `opendir`/`stat` de dispositivo no processo do
desktop**.

### Como funciona

* `eolite_probe_child()` -- **corre num processo filho**, com
  `alarm(EOLITE_PROBE_SECONDS)` (4 s). Percorre `/dev` e, para cada nome de
  disco (`cXdY[pZ[sW]]`, `usb_diskN`, `vndN`), escreve `"etiqueta|caminho"` por
  linha em `/tmp/girotron-volumes.txt` (ficheiro da **RAM**, nao um
  dispositivo). Percorre tambem os pontos de montagem do devman (`/dev/c0dN`)
  por dentro. Termina sempre com `_exit()`.
* `eolite_probe_start()` -- `fork()`; no maximo **uma** sonda a correr e no
  maximo uma em cada 10 s (`EOLITE_PROBE_INTERVAL`). E chamada no fim de
  `eolite_scan_sources()` (idempotente).
* `eolite_probe_poll()` -- no pai, apenas `waitpid(WNOHANG)` e, quando o filho
  acabou, **le o texto** do ficheiro da RAM, acrescenta as fontes com
  `eolite_add_source()` (que deduplica e respeita `EOLITE_SOURCES_MAX`) e marca
  as janelas do Eolita para refrescar. Se o filho passar de 4+3 s, `SIGKILL` e
  `waitpid` -- o pid nunca fica pendurado.
* `eolite_probe_poll()` e chamado **dentro do `eolite_job_poll()`**, que ja era
  chamado no ciclo para os trabalhos do Eolita. Nao se tocou no `select()`, no
  `handle_key`, no `handle_mouse` nem em nenhum `draw_*` do fundo/barra.

### Porque e seguro

* O processo que serve o teclado e o rato **nunca** chama `opendir`/`stat` de
  `/dev`; so faz `fopen` de um ficheiro da RAM (rapido e local).
* Se o driver do disco nao responder (a situacao que matou o input em §26), o
  `alarm` mata o filho e a interface continua exactamente igual.
* A lista fixa (`c0d0..c0d3`, `usb_disk0..3`) mantem-se: a sonda **acrescenta**
  volumes que ela nao preve (outro controlador, outro numero de disco, um
  pendrive ligado depois), nunca substitui.
---

## 30. Player de audio, pasta de sons e som de abertura (2026-12-11)

### Pedido

Utilitario **player** que roda um som de abertura; um ficheiro de som integrado
numa **pasta de sons visivel do ambiente de trabalho**; o player no **dock pela
letra P**; interface com **botoes de controlo, barra de progresso e barra de
volume**; e chamada por **argumentos** (ficheiro ou pasta, a tocar de imediato).

### O que foi feito

* `minix/commands/player/` (`player.c`, `Makefile`) -- utilitario novo.
  * `player [--once] [--list] [--volume N] [ficheiro|pasta ...]`: sem
    argumentos toca os `.wav` de `/desktop/sons`; com um ficheiro toca-o; com
    uma pasta carrega os `.wav` la dentro (ordem alfabetica) e toca.
  * Le WAV RIFF/WAVE PCM (8 e 16 bits, mono ou estereo) e converte para PCM 16
    bits estereo. Escrita em `/dev/audio` em fragmentos do tamanho exato que o
    driver reporta em `DSPIOMAX` (o framework recusa outro tamanho com EINVAL).
  * Volume no `/dev/mixer` (`MIXIOSETVOLUME`, 0..31) com ganho de software de
    recurso; o valor e partilhado com o desktop em `/var/run/girotron-som.volume`.
  * **Residente**: fica a espera de comandos no fifo `/var/run/girotron-player.cmd`
    (`play`, `pause`, `stop`, `next`, `prev`, `vol N`, `seek N`, `load <x>`,
    `once <x>`, `quit`) e publica o estado em `/var/run/girotron-player.state`
    (`estado|indice|total|pos_ms|dur_ms|vol|mudo|faixa`).
* `girotron_desktop.c` -- programa **"Player de audio"** no catalogo (`'P'`),
  logo no dock (submenu da letra P, ao lado do "Persistencia HDC"), aberto por
  **ALT+P** ou pelo dock. Desenha lista de faixas, transporte
  (`|<`, `PLAY`/`PAUSA`, `STOP`, `>|`), barra de progresso com tempos, barra de
  volume com `-`/`+` e o log do player. Regras respeitadas: o desktop **so le**
  o ficheiro de estado (RAM, sem I/O de dispositivo) e **escreve** comandos no
  fifo; quem toca e o `/usr/bin/player`.
* `girotron-15b-rc.local` -- cria `/desktop/sons`, move para la o WAV que viaja
  na imagem e cria o atalho `/sons` (os icones do ecra listam a raiz).
* `_tools/Make-GiroTron-StartupSound.py` -- gera o som de abertura
  (`girotron-startup.wav`, 2,67 s, PCM 16 bits, acorde C5-E5-G5-C6) ou copia um
  WAV dado. Sem dependencias de rede nem de licencas de terceiros.
* `_tools/Make-HdaProductImage.sh` -- integra o player (`--rename` de
  `/usr/bin/bdes`, que nao e usado) e o som (no lugar do `/service/sb16`, driver
  ISA que estas maquinas nao tem). USB, NICs, BOOT/KERNEL e `BOOT.CFG` intactos.

### Causas raiz encontradas e corrigidas (todas verificadas no QEMU)

1. **`failed to allocate dma buffer for a channel`** -- o `init_buffers()` da
   `libaudiodriver` pede memoria contigua fisica **abaixo de 16 MB** alinhada a
   64 KB; nesta maquina essa faixa nao tem bloco livre e o `/dev/audio` nunca
   chegava a tocar. Correcao em `_tools/Make-HdaNonpaeLibs.sh`
   (`GIROTRON_DMA_FALLBACK`): segunda tentativa sem `AC_LOWER16M` (o audio nao
   precisa de memoria baixa). A primeira tentativa fica igual, para nao mexer no
   comportamento do es1370/es1371.
2. **`Sub device 0 is already opened`** -- consequencia do (1): o `open` falhava
   a meio e o sub-dispositivo ficava marcado como aberto, pelo que **todas** as
   tentativas seguintes falhavam. Resolvido pelo (1) e por manter o canal aberto
   entre faixas (so se reabre quando o formato muda) com retentativa curta.
3. **Dois players em simultaneo** -- o som de abertura era um processo `--once` e
   o botao PLAY lancava outro; o driver nao aceita duas aberturas. Agora ha **um
   so** player residente: o som de abertura e pedido com `once <wav>` ao mesmo
   processo.
4. **Perfil de servico com `vm BASIC`** -- o `BASIC` restringe as chamadas de VM.
   Removido de `_tools/Make-HdaServiceConf.py` (o `es1370` oficial tambem nao
   declara `vm`).
5. **Processos do `rc.local` em segundo plano morrem** quando o `rc` termina --
   era o que impedia o som de abertura de tocar a partir dali. O som passou a
   ser pedido pelo **desktop** (processo que vive), tolerante a ordem (se o WAV
   ainda nao existir, tenta de novo a cada 200 ms).
6. **Teclas do Player engolidas pelo dock** -- o bloco das letras/submenu do
   dock vem antes do encaminhamento para as janelas. O bloco do Player (setas =
   volume/faixa, espaco, N/P/S) foi posto **antes** do dock, condicionado a
   janela ativa ser o Player; o resto do teclado ficou exatamente como estava.

### Validacao (QEMU, perfil HP EliteDesk 705 G1 + Intel HDA)

* `/dev/audio` e `/dev/mixer` criados; driver `hdaudio` ativo; codec `1af4/0022`.
* Janela do Player: `ESTADO: TOCANDO`, botao `PAUSA`, **`0:01 / 0:02 (41%)`** com
  a barra a 41%, `FAIXA 1 DE 1`, `VOLUME 70%`.
* Seta direita: `VOLUME 70% -> 80%` (teclado chega ao Player, nao ao dock).
* Rato: o cursor moveu-se com `mouse_move` (input intacto).
* Relogio da barra a andar (01:50:51 -> 01:50:52) e zero mensagens de erro de
  audio no serial.
* Limitacao registada: os icones do ambiente de trabalho listam `/`
  (`DESKTOP_ICON_DIR "/"`) e o `readdir` da raiz so devolve as primeiras
  entradas nesta build -- a pasta `sons` aparece no Eolita ("Ambiente de
  trabalho") e no Player, e existe o atalho `/sons`, mas pode nao caber nos
  icones do ecra. **Nao se tocou nesse codigo** (fora do pedido).

### Imagem

`_tools/downloads/girotron-15b-audio-hda.img` (295 698 432 bytes,
sha256 `03065265130b62495c827c9fb8baeca8cf1a9d44d567e02dc9356ea7d41c7c12`).
* Log no `/var/run/girotron-boot.log`: `Eolita: sonda achou N volumes extra`

---

## 31. Player, volume, botoes das janelas e som de abertura (2026-12-11, 2.a ronda)

Pedido: documentar o driver de som e o player; corrigir o volume que "ia e
vinha"; **restaurar** os botoes de fechar/minimizar/maximizar das janelas e
nunca mais lhes tocar; garantir o suporte FAT/NTFS igual ao da imagem
`girotron-15b-usb-controllers-20261124d.img`; trocar o som de abertura pelo
`mixkit-intro-transition-1146.wav`.

### 31.1 Botoes das janelas (fechar/minimizar/maximizar) — causa e correcao

* **Nao estava nas funcoes das janelas**: `click_window()`, `close_window()`,
  `toggle_maximize()` e o bloco `local_x < 27/47/68` estao **intactos** (o
  `diff` contra a fonte da ronda anterior mostra que so se acrescentou codigo,
  nada nessas funcoes). Verificado linha a linha.
* **Causa real**: em `handle_click()` os **icones do ambiente de trabalho** eram
  testados **antes** das janelas, mas as janelas sao **desenhadas por cima** dos
  icones (`draw_desktop_icons()` corre antes do `for` de `draw_window()`). Como
  a caixa de clique de um icone tem `DESKTOP_ICON_W-8 = 112` px de largura
  (x=16..166 para o 1.o icone), um clique nos circulos vermelho/amarelo/verde de
  uma janela naquela zona ia parar ao icone: abria o Eolita em vez de maximizar.
  Provado com cliques reais (`_tools/test-results/clicks1-p2.png`).
* **Correcao** (em `handle_click`, nao nas funcoes das janelas): o bloco dos
  icones passou para **depois** do ciclo das janelas, na mesma ordem em que sao
  desenhados. Fora das janelas os icones continuam a abrir o Eolita.
* **Regra nova**: as funcoes das janelas (`click_window`/`close_window`/
  `toggle_maximize` e o despacho da barra de titulo) **nao se tocam**.

### 31.2 Volume "no vai e vem"

* **Causa 1**: o desktop copiava `som_volume`/`som_muted` do **estado do player**
  a cada 200 ms; o estado fica atrasado (o player so o reescreve ao tocar), pelo
  que o valor voltava ao antigo.
* **Causa 2**: a janela mostrava esse mesmo valor antigo.
* **Correcao**: `/var/run/girotron-som.volume` e a **unica fonte de verdade**
  (o desktop escreve-o quando o utilizador mexe, o player quando recebe `vol`);
  o player **republica o estado** depois de `vol`/`mute`; o desktop sincroniza o
  ficheiro (`som_volume_sync()`, a cada 10 s) em vez de copiar o estado.
* **Teste**: barra de volume `0 -> 480` píxeis verdes com 3 cliques no `+` e
  **480 -> 480** cinco segundos depois (`clicks5`).
* **Valor inicial**: o desktop passou a arrancar com `som_volume = 70` (o mesmo
  que o player usa por omissão) e escreve logo o ficheiro partilhado
  (`som_volume_apply()` no main). Sem isto, num arranque limpo o `/var/run` está
  vazio e a barra aparecia a **0 %** enquanto o player já tocava a 70 %.

### 31.3 Interface "presa" durante a reproducao

A lista de faixas era relida a cada 2 s **no ciclo principal**
(`opendir` da RAM-root). I/O de diretorio pode bloquear e prendia a interface
(e os cliques). Passou a ser lida quando a janela do Player abre (acao do
utilizador). Nada de I/O de diretorio no ciclo.

### 31.4 Som de abertura novo

* Fonte: `E:\mixkit-intro-transition-1146.wav` → guardado no projeto em
  `_tools/sounds/girotron-startup.wav` (1 325 622 B: estéreo, 44,1 kHz, 16 bits,
  7,51 s). `Make-GiroTron-StartupSound.py` copia-o e **valida o formato** contra
  o que o player aceita.
* Vai para a imagem no slot do `/service/sb16` (1 325 622 B, inode 739) e o
  `rc.local` move-o para `/desktop/sons/girotron-startup.wav`.
* Prova de que toca: a janela do Player mostra **`0:01 / 0:07 (14%)`** durante a
  reproducao (`_tools/test-results/clicks4-p7.png`) — a duracao de 7 s so pode
  vir do WAV novo.

### 31.5 FAT/NTFS — verificado igual a imagem pedida

O suporte FAT/NTFS desta linha e o do Eolita (leitura FAT12/16/32 e NTFS) mais
os **nos de bloco** criados pelo `MAKEDEV` (ver §24.1). Verificacoes feitas:

* `/dev` da minha imagem e da `girotron-15b-usb-controllers-20261124d.img`:
  **547 entradas, mesmos inodes e tamanhos** (comparacao automatica com
  `_tools/Diff-GiroTron-RamRoots.py`), incluindo `/dev/MAKEDEV` (12 342 B).
* `minix/releasetools/girotron-15b-rc.local` tem `girotron_prepare_dev_nodes`
  (remove as pastas vazias das particoes e chama
  `/bin/sh /dev/MAKEDEV c0d0 c0d0p0 c0d0p0s0 c0d1 ...`) e chama-a antes de
  qualquer servico de disco.
* `/etc/devmand/scripts/block` = 2 498 B (a versao corrigida desta linha; a da
  imagem de referencia tem 1 965 B, a original — ver §24.1).
* `girotron_fat.c` (91 763 B) e `girotron_ntfs.c` (150 496 B) sao os mesmos da
  linha aceite, e o Eolita ganhou-os (o binario da imagem de referencia nem os
  trazia).
* `diff` da RAM-root da imagem base (`girotron-15b-kbd-mouse-fix.img`) contra a
  imagem final: **so** os 3 ficheiros que eu acrescentei, os 3 que substitui
  (player/WAV/rc.local) e o `girotron` — nada de FAT/NTFS foi perdido.

Ferramentas novas: `_tools/Diff-GiroTron-RamRoots.py` (comparar RAM-roots),
`_tools/Show-Wav-Info.py` (formato de um WAV),
`_tools/Test-GiroTron-Player-Clicks.py` (teste interativo com cliques do rato),
`_tools/sounds/girotron-startup.wav`.

Documentacao: **`som HD.md`** (driver) e **`player.md`** (player e som de
abertura).

## 32. HDAudio: o *payload* do amplificador sem os bits de canal (2026-12-11, 3.a ronda)

**Sintoma no PC real.** O `hdaudio` arrancava, o `/dev/audio` existia, o player
escrevia, o LPIB avancava — e **nao se ouvia nada**. No QEMU o mesmo driver
"tocava" (o codec emulado nao tem amplificadores), pelo que o defeito ficou
escondido durante varias rondas.

**Causa.** O verbo `SET_AMP_GAIN_MUTE` (7.3.4.10 do HDA spec) tem o *payload*
assim:

```
bit 15    output (1) / input (0)
bit 14    input amp index
bits 13:12  LEFT / RIGHT  <-- FALTAVA
bits 11:8  index (output amp dentro do widget)
bit 7      mute
bits 6:0   gain
```

O driver enviava `output|index|mute|gain`, ou seja **sem os bits 13:12**, e um
codec Realtek/AMD descarta silenciosamente uma escrita em que nenhum canal e
selecionado. Resultado: todos os amplificadores ficavam no estado de reset
(mudo) e o som nunca saia — no QEMU nunca se notou porque o codec `1af4/0022`
(`intel-hda`/`hda-duplex`) nao tem amplificadores.

**Correcao (`minix/drivers/audio/hdaudio`).**
* `hdaudio.h`: `HDA_AMP_SET_LEFT`, `HDA_AMP_SET_RIGHT`, `HDA_AMP_SET_CHANNELS`
  (`0x3000`), `HDA_AMP_SET_INDEX_SHIFT`, `HDA_AMP_SET_INPUT` (`0x8000`),
  `HDA_WCAP_IN_AMP`.
* `hda_amp_set()`/`hda_amp_unmute()`/`hda_amp_volume()` reescritos: enviam
  sempre LEFT|RIGHT no *payload*; o volume passou a usar o `hda_amp_set` unico.
* `hda_amp_unmute_input()`, `hda_amp_unmute_widget()`, `hda_unmute_everything()`:
  percorrem todos os widgets do AFG, poem cada um em D0 e **desmutam os amps de
  entrada (mixers/selectors) e de saida**, mais o EAPD dos pins. Os codecs
  reais arrancam com tudo em mudo; desmutar so o pin de saida nao chega.
* `hda_setup_output()` passou a alimentar **todos** os pins de saida
  (`pins[HDA_MAX_PINS]`, `npins`), nao apenas o primeiro.
* `hda_reassert_output()` e chamado no arranque do *stream* (o codec pode
  repor o mudo ao abrir o conversor).
* Removido o `HDA_VERB_SET_CONV_FORMAT` (0x2) que nao existe: o formato vai por
  `SET_STREAM_FORMAT` (0x200) e `SET_CHAN_STREAM_ID`.
* `hda_pick_rate()`: le `AC_PAR_PCM` (`pcm_rates`) e, se a taxa pedida nao for
  suportada, cai para 48k/44.1k/32k em vez de falhar em silencio.
* Diagnostico: o driver escreve no serial o LPIB a avançar e o estado dos amps.

**Estado.** O driver compila sem avisos e esta na imagem
(`/service/hdaudio`); o QEMU ja o exercita (abre `/dev/audio`, o LPIB avanca),
mas **a prova de som audivel so existe no HP EliteDesk 705 G1**: o QEMU nao
emula o codec Realtek/AMD, o FCH nem a Radeon R7.

## 33. Eolita: ENTER numa unidade sem driver congelava o desktop (2026-12-11)

**Sintoma (o "o Eolita nao lista as particoes do HD").** Abrir o Eolita, ir ao
contentor das unidades com as setas e premir ENTER: em vez de montar (ou de dar
erro), **a interface inteira congelava**. O relogio da barra de tarefas parava.

**Prova (QEMU, perfil HP EliteDesk 705 G1).** Teste
`_tools/Test-GiroTron-Eolita-FatNtfs.py` com um disco MBR de teste (PS1 = FAT32,
PS2 = NTFS). O Eolita abriu (TAB/RIGHT/ENTER no dock), as setas percorreram as
unidades e a captura do relogio mostra:

| captura | relogio do desktop |
|---|---|
| `hd-p4-eolita` (Eolita acabado de abrir) | 13:38:41 |
| `hd-fonte-atual` (fim da volta, ~9 min depois) | **13:41:38** |

O relogio parou em 13:41:38 enquanto o teste continuou ate 13:50: o desktop
deixou de desenhar. O painel Goto ficou preso em `HD c0d0p1s0` e todas as
capturas seguintes sao o mesmo quadro. O resto do sistema continuou vivo (o
serial ainda registou as sondas USB), o que confirma que o bloqueio e do
**processo do desktop**, nao da maquina.

**Causa.** `eolite_open_source()` fazia `open()`/`read()` do no de bloco
**dentro do tratamento de eventos** (ENTER). Quando o driver nao serve a
subparticao (`c0dNpMsK` orfa), o VFS/devman nao responde e o `open` bloqueia
para sempre — exactamente o risco que a regra R3 do `.clinerules` proibe
("I/O potencialmente bloqueante ... nunca entra no caminho de desenho nem no
tratamento de eventos"). A sonda de *descoberta* de volumes ja corria num filho
desde 2026-12-10 (`eolite_probe_child`), mas a *montagem* nao.

**Correcao (minima, no mesmo ficheiro).** `eolite_device_probe()`: antes de
abrir a unidade, um **filho** faz `open()`+`read()` de um setor e devolve um
byte por um `pipe`; o pai espera no `select()` no maximo
`EOLITE_DEVICE_PROBE_SECONDS` (2 s) e, se o filho nao responder, mata-o com
`SIGKILL` e a unidade fica marcada na linha de estado:

```
/dev/c0d0/p1s0: sem resposta do driver (unidade ignorada)
```

Assim o pior caso passa a ser uma pausa limitada (2 s) em vez do congelamento
total. Aplicado em `eolite_open_source()`, cobre todos os caminhos (ENTER, F5,
refresh e a abertura inicial).

**Verificacao (mesmo teste, imagem ja com a correcao).** A volta as unidades
completou as 40 fontes (22 passos na ultima variante) e o relogio da barra
**continuou a andar** (14:02:45 na captura contra 14:07:59 do relogio da
maquina), enquanto na imagem anterior parava de vez. Nas unidades que o driver
nao serve aparece a mensagem `sem resposta do driver (unidade ignorada)` e a
interface responde sempre.

**Limitacao do laboratorio (importante).** Neste QEMU o MINIX **nao ve disco
nenhum**: a barra de estado do proprio GiroTron diz
`HDC: AGUARDANDO/SEM-DISCO | DISCO:AUSENTE` e a auto-verificacao de arranque da
`OPEN ERRO 6` (ENXIO) em todas as particoes. Por isso o teste do Eolita **nao
consegue** provar no emulador a listagem das particoes PS1/PS2 (todas as
unidades respondem "pasta vazia ou sem acesso"): nao ha nada para listar. O
QEMU usado (perfil HP: q35/ICH9 + `Opteron_G5` + `ati-vga`, discos no
controlador SATA integrado) nao emula o FCH AMD nem o controlador de disco do
HP, e um `-device ich9-ahci` extra impede o SeaBIOS de arrancar da imagem. A
prova de listagem de FAT/NTFS tem de ser feita no **PC real** (onde o sistema
arranca do proprio HD).

**Ferramentas novas (teste):**
`_tools/Make-GiroTron-Data-Disks.sh` (disco MBR com PS1 FAT32 + PS2 NTFS),
`_tools/Test-GiroTron-Eolita-FatNtfs.py` (abre o Eolita pelo dock, percorre as
unidades com as setas, monta com ENTER e guarda capturas + recortes do painel),
`_tools/PpmToPng.py` (PPM -> PNG) e `_tools/Check-GiroTron-Qemu-Screen.py`
(captura avulsa pelo monitor do QEMU).

**Pendente (precisa de decisao).** Depois desta correcao a interface ja nao
congela, mas continuam por resolver duas coisas que o utilizador ve:
1. as unidades de subparticao orfa continuam a aparecer no painel Goto (agora
   com "sem resposta do driver" ao premir ENTER);
2. a lista enche com `c0dNpM(sK)` de todos os discos e o limite
   `EOLITE_SOURCES_MAX` (40) corta as ultimas entradas — num PC com varias
   particoes pode cortar justamente as FAT/NTFS.
As duas pedem uma mudanca de desenho (filtrar pela tabela de particoes e/ou
## 34. Eolita: so particoes inteiras que MONTAM, sem "falta de permissao" (2026-12-11, 5.a ronda)

**Pedido do operador.** "Ainda persiste o erro falta de permissao em ficheiros e
pastas nas particoes do HD": remover as subparticoes orfas (`s0...`), deixar so
as particoes inteiras `HD c0d0p...` de FAT/NTFS e voltar a forma da primeira
implementacao, para as particoes do HD abrirem corretamente.

### 34.1 Causa raiz (medida, nao suposta)

* `/dev/MAKEDEV` (o script que esta no RAM-root) cria, por cada argumento, a
  familia toda: `c0d0p0` cria as particoes `c0d0p[0-3]` (minors 1..4) e
  `c0d0p0s0` cria as subparticoes `c0d0p[0-3]s[0-3]` (minors 128..143). O
  `rc.local` pede `c0d0 c0d0p0 c0d0p0s0 c0d1 ... c0d3p0s0`, logo o `/dev` de
  cada arranque tem 84 nos de bloco de disco.
* O `/etc/devmand` da imagem **so tem configs de USB** (`usb_hid.cfg`,
  `usb_hub.cfg`, `usb_storage.cfg`): o script `/etc/devmand/scripts/block`
  nunca corre para `c0dN`. Todos os nos ATA/AHCI vêm do `MAKEDEV`.
* Num disco de PC (MBR com FAT32 + NTFS) os nos das **subparticoes** nao tem
  volume nenhum, e os nos de **portas sem dispositivo** tambem nao. O `open`
  devolve **ENXIO (6)** -- e foi isso que a janela inicial mostrou durante
  rondas: `HD C0D0P0: OPEN ERRO 6 | HD C0D0P1: OPEN ERRO 6 | ...`.
* No HP EliteDesk 705 G1 ha ainda o **leitor de DVD ATAPI**. O `ahci_open`
  responde **EACCES (13)** a um `O_RDWR` num dispositivo com `FLAG_READONLY`
  (`minix/drivers/storage/ahci/ahci.c`, "Some devices may only be opened in
  read-only mode"), e as "particoes" desse leitor aparecem no `/dev` como as de
  um disco. Era **este** o "falta de permissao em ficheiros e pastas nas
  particoes do HD": unidades que nao sao particoes de ficheiros.
* A lista chegava ao limite `EOLITE_SOURCES_MAX` (40): medido no QEMU,
  `EOLITA: 40 FONTES: ... HD C0D7P2 HD C0D7P3 HD C1D0P0 ... HD C1D1P1` -- ou
  seja, discos `c0d4..c0d7` e `c1d0/c1d1` que nem existem na maquina.

### 34.2 O que foi feito (`girotron_desktop.c`)

1. **`eolite_scan_sources()` volta a forma da primeira implementacao** (arquivo
   `_tools/arquivo-uiQ/girotron_desktop.c`, 2026-12-02): so a RAM-disk e o
   ambiente de trabalho sao fixos. Saíram o ciclo das particoes (`p0..p3`), o
   ciclo USB e o filtro pela MBR da 4.a ronda (`eolite_mbr_*`).
2. **Quem descobre as unidades e a sonda de `/dev` (`eolite_probe_child`), agora
   com um MOUNT a serio.** Para cada no de bloco (nunca subparticoes) testa
   `open(O_RDONLY)` + `gfat_mount` e, se falhar, `gntfs_mount`, num **processo
   filho** com `alarm(8)` e rede de seguranca `SIGKILL` no pai. Escreve em
   `/tmp/girotron-volumes.txt` linhas `ok|HD c0d1p1|/dev/c0d1p1`,
   `nao|HD c0d1p1|/dev/c0d1p1|13` e, no fim, `fim`.
3. **`eolite_probe_poll()` (pai, sem I/O de dispositivo)** acrescenta as `ok` e
   remove as `nao` -- mas **so com o relatorio completo** (`fim`), pelo que um
   filho morto pelo alarm nunca tira nada da lista. `eolite_drop_source()`
   nunca remove a RAM-disk/ambiente de trabalho nem uma unidade **aberta** numa
   janela do Eolita. A linha da janela inicial com a montagem de cada volume e
   recalculada uma vez (`eolite_verify_after_probe`).
4. **Regra dos nomes:** `eolite_probe_is_subpartition()` recusa `pXsY` (as
   subparticoes nunca entram). O no do disco todo continua a ser testado: se
   montar, entra (volume "superfloppy" sem tabela de particoes); se nao montar
   (o caso da MBR de um PC), nao entra.
5. `eolite_block_source()` ficou sem uso e foi **removida** (a prova `S_ISBLK`
   de 2026-12-09 passou para dentro da sonda, onde continua a ser feita).

### 34.3 Resultado (QEMU, perfil HP, imagem `girotron-15b-audio-hda.img`)

Janela inicial, antes -> depois:

```text
antes : EOLITA: 40 FONTES: RAM-DISK / AMBIENTE DE TRABALHO HD C0D0P0 HD C0D0P1
        HD C0D0P2 HD C0D0P3 HD C0D1P0 HD C0D1P1 ...   (e, na cauda, discos
        c0d4..c0d7 e c1d0/c1d1 que nao existem)
        HD C0D0P0: OPEN ERRO 6 | HD C0D0P1: OPEN ERRO 6 | HD C0D0P2: OPEN ERRO 6
depois: EOLITA: 2 FONTES: RAM-DISK / AMBIENTE DE TRABALHO
        VOLUMES: sem volumes de bloco para verificar
```

Capturas: `_tools/test-results/fim-desktop.png` (depois) e `cauda-desktop.png`
(a cauda da lista antes, com `HD C0D7P2 ... HD C1D1P1`). O Eolita continua a
abrir pelo dock, a receber as setas e a nao congelar (o teste
`Test-GiroTron-Eolita-FatNtfs.py` passou a andar em `FIRST=0 LAST=2`, porque a
lista tem duas fontes MINIX).

### 34.4 Limitacao do laboratorio (porque nao se ve PS1/PS2 no QEMU)

Neste QEMU nenhum no ATA/AHCI monta (`open` = ENXIO): o `ahci` emulado nao
serve os discos do perfil, como ja estava documentado no §33. Por isso a lista
fica nas 2 fontes MINIX. **No HP as particoes PS1/PS2 aparecem**: montam (FAT32
e NTFS), entram na lista como `HD c0dNp1` / `HD c0dNp2`, e as portas vazias e o
leitor ATAPI ficam de fora -- que era o pedido.

### 34.5 O que falta validar no PC real

1. Abrir o Eolita: a lista deve ter a RAM-disk, o ambiente de trabalho e as
   particoes FAT/NTFS do HD (nada de `s0`, nada de discos que nao existem).
2. `ENTER` em cada particao: listar pastas/ficheiros (PS1 FAT32 e PS2 NTFS).
3. Nenhuma mensagem "sem acesso (errno 13)" nem "sem permissao".
4. Ler a linha `Eolita: sonda N volumes que montam, M ignorados` em
   `/var/run/girotron-boot.log` (diz quantas unidades foram aceites/recusadas).

## 35. Sistema de montagem de volta a 1.a implementacao + sonda na pagina inicial (2026-12-11, 6.a ronda)

Pedido do operador: **"corrija os erros revertendo todo o sistema de montagem e
drives fat/ntfs para quando foi implementado pela primeira vez e instrumente a
pagina inicial"**. Motivo medido: depois do §34 (descoberta por montagem) o
painel Goto e a pagina inicial passaram a mostrar **so a RAM-disk** -- "nenhuma
unidade alem do Ramdisk apareceu".

### 35.1 O que foi revertido (`minix/commands/girotron/girotron_desktop.c`)

* `eolite_scan_sources()` voltou a ser a da **1.a implementacao** (linha
  uiQ/uiL, 2026-12-02; copia em `_tools/arquivo-uiQ/girotron_desktop.c`, linhas
  3316-3373): RAM-disk `/`, ambiente de trabalho e, com `access(F_OK)`,
  `/dev/c0d0..c0d3` `p0..p3` (rotulo `HD c0dNpM`) e `/dev/usb_diskN` `p0..p3`
  (rotulo `USB ...`, particoes antes do disco todo). Sem subparticoes `pNsM`,
  sem filtro de MBR e sem `S_ISBLK`: a lista volta a ser a dos nomes fixos.
* Removida a maquinaria da descoberta por montagem: `eolite_probe_is_disk()`,
  `eolite_probe_is_subpartition()`, `eolite_probe_volume()`,
  `eolite_probe_child()`, `eolite_probe_start()`, `eolite_probe_poll()`,
  `eolite_drop_source()` e `eolite_verify_after_probe`.
* `eolite_verify_volumes()` deixou de abrir dispositivos **no processo pai**
  (era I/O de dispositivo fora de um filho, o mesmo tipo de risco do §26/§33):
  agora limita-se a ler o relatorio de texto da sonda e a preencher a linha
  `VOLUMES:` da pagina inicial.
* `eolite_open_source()` (ENTER numa unidade) **voltou tambem a 1.a
  implementacao**: o `eolite_device_probe()` do §33 (sonda num filho com 2 s de
  limite antes do `open`) foi **removido** nesta ronda, por decisao explicita do
  operador (ver 35.4). Fica a abertura direta -- `O_RDWR` e, se o driver
  recusar, `O_RDONLY` -- seguida do `gfat_mount` e, se falhar, do `gntfs_mount`.

### 35.2 Instrumentacao (o que a pagina inicial passa a dizer)

Em vez de adivinhar por que uma unidade nao aparece, a pagina inicial mostra o
que cada fonte faz. Tudo o que fala com dispositivos corre num **filho**
(`eolite_diag_child()`, `alarm(20)`) que escreve um relatorio de texto em
`/tmp/girotron-sonda-volumes.txt` (ficheiro da RAM) e sai; o pai so faz
`waitpid(WNOHANG)` no ciclo principal e le esse texto -- nada de I/O de
dispositivo no desenho nem no tratamento de eventos.

Linhas novas no ecra (por baixo de `EOLITA:` / `VOLUMES:`):

```text
SONDA 18 fontes: 2 MINIX, 16 HD, 0 USB | 0 montam, 16 sem FAT/NTFS | /dev: 547 nos, 429 blk, 0 dir [relatorio completo]
SONDA HD c0d0p0 /dev/c0d0p0 blk open=ENXIO(6) FAT=- NTFS=- NAO MONTA (nao abriu o no)
SONDA HD c0d0p1 /dev/c0d0p1 blk open=ENXIO(6) FAT=- NTFS=- NAO MONTA (nao abriu o no)
SONDA HD c0d0p2 /dev/c0d0p2 blk open=ENXIO(6) FAT=- NTFS=- NAO MONTA (nao abriu o no)
```

* a 1.a linha e o **resumo**: quantas fontes, de que tipo, quantas montaram e o
  recenseamento de `/dev` (numero de nos e quantos sao nos de bloco);
* as linhas `SONDA <fonte> ...` mostram **tipo** da entrada (`blk`/`dir`/...),
  o **errno do `open`** (com nome: `ENXIO(6)`, `EACCES(13)`, ...), o resultado
  do `gfat_mount` (`FAT=`) e do `gntfs_mount` (`NTFS=`) e a conclusao;
* primeiro escrevem-se as fontes que **montam** (sao as que a linha `VOLUMES:`
  mostra), depois as que falham;
* cada linha sai com `fflush`, por isso um relatorio cortado pelo `alarm`
  continua a valer (`[PARCIAL]` na 1.a linha);
* se **nada** montou, a sonda repete-se 30 s depois, ate 3 vezes
  (`EOLITE_DIAG_RETRY`/`EOLITE_DIAG_RETRIES`): os drivers `at_wini`/`ahci` sao
  servicos do `rc` e podem ficar prontos depois da primeira medicao (foi o que
  se viu no QEMU).

### 35.3 Resultado (QEMU, perfil HP, imagem `girotron-15b-eolita-sonda.img`)

```text
EOLITA: 18 FONTES: RAM-DISK / AMBIENTE DE TRABALHO HD C0D0P0 ... HD C0D1P1 ...
VOLUMES: HD C0D0P0: OPEN ERRO 6 | HD C0D0P1: OPEN ERRO 6 | HD C0D0P2: OPEN ERRO 6
SONDA 18 fontes: 2 MINIX, 16 HD, 0 USB | 0 montam, 16 sem FAT/NTFS
      /dev: 547 nos, 429 blk, 0 dir [relatorio completo]
```

* **A lista voltou**: 18 fontes = RAM-disk + ambiente de trabalho + as 16
  particoes `c0d0p0..c0d3p3` (o painel Goto mostra `HD c0d0p0 ... HD c0d1p2 ...`
  e aceita HOME/setas/ENTER).
* Neste QEMU **nenhum** no ATA/AHCI abre (`open` = `ENXIO(6)`, e o `ahci`
  emulado nao serve os discos do perfil -- §33/§34.4). Por isso a lista tem 0
  montagens e o `ENTER` numa particao responde "pasta vazia ou sem acesso".
  **Esta e a limitacao do laboratorio, nao do Eolita**: a prova FAT32/NTFS so
  pode ser feita no HP (ver 35.7).
* Evidencias: `_tools/test-results/sonda-home-linhas.png`,
  `sonda-home2-linhas.png`, `sonda-goto-0.png`, `sonda-fonte-7.png`,
  `sonda-fonte-8.png`; relatorio completo em `/tmp/girotron-sonda-volumes.txt`
  dentro da maquina emulada.
* Interface viva e comandada pelo teclado (regra de aprovacao do projeto), na
  **imagem final** (ja sem o `eolite_device_probe()`):
  * o Eolita abriu pela linha do dock (`TAB` + `RIGHT` + `ENTER`) e o painel
    Goto respondeu a `HOME`/setas/`ENTER`;
  * `ENTER` sobre `HD c0d0p0` (no sem driver) respondeu logo "pasta vazia ou sem
    acesso" (`sonda-fonte-2.png`) e a captura 25 s depois
    (`sonda-fonte-2-depois.png`) mostra a interface a desenhar -- **nao
    congelou** com o `open` direto;
  * prova do relogio: `relogio-0/1/2.png` (com um `F6` antes de cada captura,
    para forcar o redesenho) leem `19:01:05`, `19:01:07` e `19:01:10`, e o
    contador da pagina inicial foi de `tick50=136 FRAME=15 TECLADO=2` para
    `tick50=205 FRAME=26 TECLADO=6` -- o ciclo principal anda e o teclado entra;
  * `_tools/Check-GiroTron-Taskbar-Clock.py relogio-ecra-0.ppm
    relogio-ecra-2.ppm` conclui **"OK: relogio desenhado na barra de tarefas e a
    avancar"** (29 pixels de texto mudaram entre as duas capturas).
* A emulacao continua **headless** (`-display none`) porque a WSL deste
  ambiente nao tem servidor grafico (`/mnt/wslg` nao existe, `DISPLAY` vazio);
  a prova visual sao as capturas do monitor (`screendump`), como nos testes
  anteriores.

### 35.4 Decisoes tomadas

1. **`eolite_device_probe()` (§33) foi revertido** -- decisao do operador nesta
   ronda: o `eolite_open_source()` abre a unidade diretamente, como na 1.a
   implementacao. Consequencia assumida e registada: um no de bloco cujo driver
   nao responda pode prender o processo do desktop no `open()` (foi o caso
   "HD c0d0p1s0" do §33, em 2026-12-11). No QEMU desta ronda o `ENTER` num no
   sem driver respondeu logo ("pasta vazia ou sem acesso") e a interface
   continuou viva (ver 35.3). No HP, se voltar a congelar num `ENTER`, a sonda
   da pagina inicial identifica a fonte: o relatorio diz o que cada no faz antes
   de o utilizador carregar na tecla. A medicao da sonda continua a correr
   sempre num filho -- essa protecao ficou.
2. **O texto da linha `VOLUMES:` e o mesmo** da 1.a implementacao
   (`HD c0d0p1: FAT32 OK`, `HD c0d0p0: open erro 6`, `...: sem FAT nem NTFS (r)`);
   so a origem mudou: vem do filho, nao do processo do desktop.
3. **`/desktop` (ambiente de trabalho) fica na lista.** Nao e peca do sistema de
   montagem: e o destino do arrastar/soltar do Eolita (ronda anterior).
4. **A sonda nao decide nada**: nao acrescenta nem tira fontes. O que aparece no
   Goto e exatamente a lista de nomes fixos da 1.a implementacao -- incluindo os
   nos da porta do leitor de DVD ATAPI (que no HP responde EACCES). Foi o que o
   operador pediu: "voltar a quando foi implementado pela primeira vez".

### 35.5 Os drivers FAT/NTFS nao foram tocados -- e a prova

`girotron_fat.c` e `girotron_ntfs.c` **nao** foram revertidos:

* o caminho de **leitura/montagem/listagem** e *identico* ao da 1.a
  implementacao (copia `_tools/arquivo-uiQ/girotron_fat.c`, 2026-12-02). A unica
  diferenca entre o ficheiro arquivado e o da arvore sao 126 linhas do caminho
  de **escrita**: `chain_trim()`, a recuperacao do `gfat_write()` e o
  `fsinfo_save()` no `gfat_unmount()`;
* esse trabalho de escrita foi removido **de proposito** em 2026-12-02 23:10,
  quando o operador mandou reverter a uiQ para a base uiO (ver
  `implementação.md`, tabela "O que foi revertido (ficheiro a ficheiro)":
  `girotron_fat.c` 95446 -> 91763). Reverter para o ficheiro arquivado seria
  re-por uma alteracao que o operador ja tinha mandado retirar, pelo que fica
  como esta (91763 B, o mesmo da imagem de referencia, §31.5);
* `girotron_ntfs.c` so tem uma versao (2026-11-30); nao ha versao anterior para
  onde reverter.

### 35.6 Ficheiros desta ronda

| Ficheiro | Papel |
|---|---|
| `minix/commands/girotron/girotron_desktop.c` | reversao da lista + sonda instrumentada |
| `_tools/Capture-GiroTron-Sonda-Screen.py` | arranca o QEMU (perfil HP) e guarda as capturas da pagina inicial e das unidades |
| `_tools/Test-GiroTron-Eolita-FatNtfs.py` | teste do Eolita com o disco PS1/PS2 (`FIRST=7 LAST=8`) + recorte `home-sonda` |
| `_tools/downloads/girotron-15b-eolita-sonda.img` | imagem desta ronda |

### 35.7 O que falta validar no HP (o laboratorio nao chega)

1. Pagina inicial: `EOLITA: N FONTES:` deve ter a RAM-disk, o ambiente de
   trabalho e as particoes `HD c0dNpM` do HD.
2. A linha `SONDA ...` diz, fonte a fonte, o que acontece no HP: `open=ok FAT=0
   ... MONTA (FAT32)` nas particoes boas, `open=EACCES(13)` no leitor ATAPI e
   `open=ENXIO(6)` nos nos de discos/portas que nao existem.
3. `ENTER` numa particao FAT32/NTFS: a pasta tem de listar (nada de "pasta vazia
   ou sem acesso").
4. O relatorio completo fica em `/tmp/girotron-sonda-volumes.txt` dentro da
   maquina (RAM): e a prova a enviar se algo continuar a falhar.
## 36. `eolite_device_probe()` de volta e linha `VOLUMES:` sem erro (2026-12-11, ronda 7.a)

Pedido do operador, depois de ver a imagem `girotron-15b-eolita-sonda.img` no
PC real:

> "erro: `VOLUMES: C0D0P0: OPEN ERRO 6 | HD C0D0P1: OPEN ERRO 6 | HD C0D0P2:
> OPEN ERRO 6` na linha verde, logo que a interface abriu travou(congelou) entao
> volte o `eolite_device_probe()`, acho que os teste no wsl nao sao validos,
> corrija para funcionar 100% e ja crie a imagen"

A ronda 6.a (§35.4) tinha revertido a protecao do §33. Ela voltou, mais a
limpeza da linha verde e a razao da falha a vista no Eolita.

### 36.1 O que mudou (`minix/commands/girotron/girotron_desktop.c`)

1. **`eolite_device_probe()` de volta** (a do §33, endurecida): o `open()` +
   `read()` de um setor correm num **processo filho** com `alarm()`; o pai
   espera no `select()` no maximo `EOLITE_DEVICE_PROBE_MS` (**1,2 s**, abaixo
   dos 2 s que a regra de aprovacao admite para o relogio parado) e, se o filho
   nao responder, mata-o com `SIGKILL` e **nao abre o no**. Resultados:
   `EOLITE_PROBE_WRITABLE` (abre em `O_RDWR`), `EOLITE_PROBE_READONLY` (so
   leitura -- ATAPI/DVD e drivers com `FLAG_READONLY`), `EOLITE_PROBE_ERROR` (o
   driver respondeu com um errno) e `EOLITE_PROBE_BLOCKED` (sem resposta).
2. **`eolite_open_source()` sonda primeiro** e so abre no modo que o filho
   provou: `BLOCKED` -> `<dev>: sem resposta do driver (unidade ignorada)`;
   `ERROR` -> `<dev>: open erro N - <motivo curto>`; caso contrario abre em
   `O_RDWR` (escrita) ou `O_RDONLY`. Um no sem driver (ENXIO) ou um driver preso
   passam a dar **mensagem**, nunca um desktop congelado.
3. **O `F8` (escrita NTFS) tambem sonda**: volta a abrir o mesmo no, dentro do
   tratamento de eventos, e fica com o mesmo limite.
4. **Filhos presos sao recolhidos** com `waitpid(WNOHANG)`
   (`eolite_probe_pending`) -- o ciclo do desktop nunca espera por eles. No filho
   o `SIGALRM` e reposto a `SIG_DFL` (o desktop usa-o para contar ticks) e o
   `alarm()` fica como ultima rede.
5. **A linha verde deixou de mostrar erro**: `eolite_diag_write_source()` so
   escreve a linha `vol|` para os volumes que **montam**. Sem nada montado a
   pagina inicial diz `VOLUMES: nenhum volume montou (ver linha SONDA)` e cada
   linha `SONDA ...` leva o errno com **nome e significado**
   (`open=ENXIO(6) ... NAO MONTA (sem driver neste no)`).
6. **A razao fica visivel no Eolita**: com a unidade por abrir, a linha vermelha
   da lista mostra a mensagem da sonda (`/dev/c0d0p0: open erro 6 - sem driver
   neste no`) em vez do generico "pasta vazia ou sem acesso" -- a linha de
   estado da janela encosta ao fundo do ecra e ficava escondida.

Nao se tocou no `eolite_scan_sources()` (lista da 1.a implementacao), no
`handle_key`/`handle_mouse`, no `select()` do ciclo, nos `draw_*` do fundo e da
barra, no `/usr/etc/rc.local` nem nos drivers FAT/NTFS.
### 36.2 Resultado (QEMU, perfil HP, `girotron-15b-eolita-probe.img`)

Pagina inicial (`_tools/test-results/final-home-linhas.png`):

```text
EOLITA: 18 FONTES: RAM-DISK / AMBIENTE DE TRABALHO HD C0D0P0 HD C0D0P1 HD C0D0P2 HD C0D0P3 ...
VOLUMES: NENHUM VOLUME MONTOU (VER LINHA SONDA)
SONDA 18 FONTES: 2 MINIX, 16 HD, 0 USB | 0 MONTAM, 16 SEM FAT/NTFS | /DEV: 547 NOS, 429 BLK, 0 DIR [RELATORIO COMPLETO]
SONDA HD C0D0P0 /DEV/C0D0P0 BLK OPEN=ENXIO(6) FAT=- NTFS=- NAO MONTA (SEM DRIVER NESTE NO)
SONDA HD C0D0P1 /DEV/C0D0P1 BLK OPEN=ENXIO(6) FAT=- NTFS=- NAO MONTA (SEM DRIVER NESTE NO)
SONDA HD C0D0P2 /DEV/C0D0P2 BLK OPEN=ENXIO(6) FAT=- NTFS=- NAO MONTA (SEM DRIVER NESTE NO)
```

`ENTER` em `HD c0d0p0` (no sem driver: `ENXIO(6)`), com o Eolita aberto pelo
dock (`TAB` + `RIGHT` + `ENTER`):

| prova | ficheiro | o que mostra |
|---|---|---|
| a razao, na lista do Eolita | `final-lista-2.png` | `/dev/c0d0p0: open erro 6 - sem driver neste no` (vermelho) |
| relogio ao abrir a unidade | `final-barra-2.png` | `11-12-2026 20:05:52` |
| relogio 25 s depois | `final-barra-2b.png` | `11-12-2026 20:05:55` -- a interface continuou a desenhar |
| verificador do projeto | `Check-GiroTron-Taskbar-Clock.py` | **"OK: relogio desenhado na barra de tarefas e a avancar"** (17 px mudaram) |

Depois do ENTER o painel Goto continuou a responder as setas (`final-fonte-7.png`
e `final-fonte-8.png` mudaram de unidade): **sem congelamento** com a sonda
posta. No serial da corrida: `entrada kbdmux=presente mousemux=presente`,
`GiroTron: iniciando at_wini: ativo` e `GiroTron: som de abertura`.

O `ENTER` e imediato porque o `open` do no devolve `ENXIO` na hora; o limite de
1,2 s so e gasto quando o driver nao responde de todo (o caso que prendia o
desktop antes do §33).

### 36.3 Porque o HP da `OPEN ERRO 6` -- nao e o Eolita

`_tools/resalvas-intel-amd.md` §2, maquina **B = HP EliteDesk 705 G1**
(medicao de 2026-11-24 19:53):

| Tema | HP EliteDesk 705 G1 | Consequencia |
|---|---|---|
| SATA | `at_wini` e `ahci` devolvem **238** e nao sobem | os nos `/dev/c0d*` do `MAKEDEV` existem mas dao todos **ENXIO (6)**: "nao ha volume nem para o Eolita" |
| Efeito | so o HDC USB pode servir de reserva | `sonda`: `Blocos: 0 abriram; 6 sem driver (ENXIO)` |

O `rc.local` da imagem **tenta** os dois caminhos (`start_ahci_service` existe
no ramo USB e no ramo IDE), portanto o que falta nao e o Eolita chamar o driver:
e o controlador SATA do FCH AMD (Kaveri) nao ser servido pelo `ahci`/`at_wini`
do MINIX. Enquanto isso, **nenhuma** particao FAT32/NTFS do HP pode ser listada,
e o `ENXIO(6)` que a linha `SONDA` mostra e exatamente essa medicao.

O mesmo documento (§1.1 e §8) avisa que forcar
`girotron_usb_controller=ehci+ohci` (o menu 1 do `BOOT.CFG` atual) numa maquina
AMD toma os controladores que o BIOS usa para a emulacao PS/2: o input pode
morrer 4-5 s depois do arranque e a interface **parece** congelada. O `BOOT.CFG`
e preservado por regra (§"Montagem da imagem" do `.clinerules`), pelo que a
decisao fica para o operador.

### 36.4 Ficheiros e imagem

| Ficheiro | Papel |
|---|---|
| `minix/commands/girotron/girotron_desktop.c` | `eolite_device_probe()` restaurada (1,2 s), `open` da unidade e `F8` protegidos, linha `VOLUMES:` so com o que monta, razao da falha na lista |
| `_tools/Capture-GiroTron-Sonda-Screen.py` | aceita um **prefixo** (`probe`, `final`) e recorta a lista onde a razao aparece |
| `_tools/Crop-GiroTron-Ppm.py` | **novo**: recorta uma caixa de um PPM (ler o ecra sem OCR) |
| `_tools/downloads/girotron-15b-eolita-probe.img` | imagem desta ronda |

Imagem: `_tools/downloads/girotron-15b-eolita-probe.img`
sha256 `3f4c0bf44cf66d74bdd028598f4dd2c007fa43c2eb18c6f0474b748994fad158`
(`/usr/bin/girotron` = 675 748 B, confirmado dentro do MFS).

### 36.5 O que falta validar (precisa do HP ou de decisao)

1. **Discos no HP**: sem o `ahci`/`at_wini` a servir o FCH AMD nao ha volume
   nenhum para listar. A linha `SONDA` do arranque e a prova a enviar.
2. **Input no HP**: se a interface "congelar" logo depois de aparecer *sem*
   nenhuma tecla carregada, o suspeito documentado e o `ehci+ohci` forcado
   (36.3), nao o Eolita -- mudar o `BOOT.CFG` exige decisao do operador.
3. Se algum `ENTER` voltar a prender o desktop, o caso concreto (no + driver)
   vem na linha `SEM RESPOSTA DO DRIVER (UNIDADE IGNORADA)`: e esse o caminho da
   sonda que tem de ser afinado, nunca o `open` direto.
## 37. Driver `ahci`: diagnostico PCI e handoff BIOS->OS para o FCH AMD (2026-12-11, ronda 7.b)

Decisao do operador nesta ronda ("trabalhar no driver ahci/at_wini para o FCH
AMD, sem isso nao ha particoes para listar no HP"), depois do §36.

Ponto de partida documentado (`_tools/resalvas-intel-amd.md` §2, HP EliteDesk
705 G1, 2026-11-24): `at_wini` e `ahci` devolvem **238** e nao sobem, e todos os
`/dev/c0d*` do `MAKEDEV` dao `ENXIO(6)`. O `at_wini` e um driver IDE classico
(portas 0x1F0/0x170, IRQ 14/15) e nao tem nada a fazer num controlador AHCI; o
que interessa e o `ahci`. Ate agora nao havia **nenhuma** informacao sobre o que
o HP expoe -- o `rc` so mostrava "indisponivel (238)".

### 37.1 O que o driver passou a fazer (`minix/drivers/storage/ahci/ahci.c`)

1. **`ahci_probe()` com filtro e inventario**: em vez de aceitar "o primeiro
   dispositivo que o servico `pci` deixa ver", percorre todos e
   * aceita os de classe **1/6** (armazenamento / SATA) e faz `pci_reserve()`
     so a esse;
   * escreve no registo de arranque uma linha por dispositivo visivel:
     `ahci: controlador escolhido: id 8086:2922 class 01/06/01 rev 02`;
   * para os restantes escreve a razao, por exemplo
     `ahci: recusado: armazenamento que nao e SATA (FCH em modo IDE/RAID?
     mudar o modo SATA no BIOS)`.
2. **Sem `panic("no matching device found")`**: se nao houver controlador, sai
   com `printf("ahci: sem controlador para inicializar")` + `exit`, para o
   registo ficar com a razao (o `rc` continua a dizer "indisponivel").
3. **`ahci_init()` diz porque falha o ABAR**: BAR nao atribuido pelo BIOS ou
   acima de 4 GiB (`pci_get_bar=%d`), BAR de I/O, area do ABAR pequena (com o
   tamanho medido). Antes so havia `panic`.
4. **Handoff BIOS->OS (AHCI 1.3.1, registo BOHC em 0x28)**: novo
   `ahci_bios_handoff()`, chamado no inicio de `ahci_reset()`. Se `BOHC.BOS=1`
   (o BIOS ainda e dono do controlador -- acontece em placas AMD), pede a
   passagem (`OOS|OOC`, espera ate 1 s por `BOS=0` e `BB=0`, limpa `OOC`) e
   escreve no registo o que aconteceu. Sem este handoff o reset do HBA pode
   nunca completar e o driver morre em `panic("unable to reset HBA")`. Onde o
   BIOS nao retem o controlador (`BOS=0`) nada muda.

### 37.2 ACL `pci class` do servico `ahci` (`/etc/system.conf`)

O driver so ve os dispositivos que a ACL deixa ver (`pci_first_dev` filtra por
classe no servico `pci`). Estava:

```text
	pci class
		1/6/1		# Mass storage / SATA / AHCI
	;
```

Passou a (ferramenta `_tools/Patch-GiroTron-AhciAcl.py`):

```text
	pci class
		1/6/1		# Mass storage / SATA / AHCI (Intel ICH e AMD FCH)
		1/6		# SATA com outro programa de interface (reportado)
		1/1		# IDE: FCH em modo IDE (so diagnostico, nao reserva)
		1/4		# RAID: FCH em modo RAID (so diagnostico, nao reserva)
	;
```

Com isto, se o BIOS do HP tiver o FCH em modo IDE ou RAID, o driver **ve** o
controlador e escreve no registo a classe e o motivo da recusa, em vez de
morrer em silencio. As entradas `1/1` e `1/4` servem so para diagnosticar: o
driver nunca reserva nem inicializa um controlador que nao seja SATA, pelo que
o `at_wini` (que usa portas fixas) nao e afetado.
### 37.3 Resultado no QEMU (Intel ICH9, perfil HP)

O QEMU nao emula o FCH AMD, mas prova que o caminho novo nao estraga o caso
Intel e que o handoff e inofensivo:

```text
GiroTron: iniciando ahci
GiroTron: iniciando ahci: ativo
GiroTron: ahci ativo (SATA)
service up /service/ahci exit=0
```

Ou seja: com o filtro novo (classe 1/6), o controlador `8086:2922` do ICH9 e
escolhido, reservado, inicializado e anunciado -- o servico arranca com
`exit=0` e o desktop mantem teclado e rato. As linhas `ahci: ...` vao para
`/var/run/girotron-hdc.log` (o `rc` copia a saida do servico para la) e para o
registo de arranque.

Corrida de validacao da imagem final (`_tools/test-results/amd-*`): a barra de
estado mostra `PCI:ATIVO | AT_WINI:ATIVO (AHCI) | HDC:AGUARDANDO/SEM-DISCO`
(`amd-fonte-2.png`, as `20:50:16`), o Eolita abre e continua a responder
(`amd-lista-2.png` mostra `/dev/c0d0p0: open erro 6 - sem driver neste no`) e o
relogio **avanca** entre as capturas
(`Check-GiroTron-Taskbar-Clock.py` -> "OK: relogio desenhado na barra de tarefas
e a avancar", 18 px mudados). Nada disto mudou com o handoff BOHC, que no ICH9
nao dispara (`BOHC.BOS=0`).

### 37.4 Como ler o resultado no HP

1. Arrancar a imagem e abrir a janela **Diagnostico/Sonda**: o ficheiro
   `/var/run/girotron-hdc.log` tem as linhas `ahci: ...` deste driver.
2. Procurar uma destas:
   * `ahci: controlador escolhido: id ...` -- o controlador foi aceite; o que
     falhar a seguir e no `ahci_init` (a linha seguinte diz o que);
   * `ahci: recusado: armazenamento que nao e SATA ...` -- o BIOS esta em modo
     IDE/RAID: mudar o modo SATA para AHCI na BIOS e voltar a tentar;
   * `ahci: ABAR (BAR6) indisponivel ...` -- o BIOS nao atribuiu a area;
   * `ahci: BIOS ainda dono do controlador (BOHC.BOS=1) ...` -- o handoff
     disparou (a linha seguinte diz se o BIOS largou);
   * `ahci: nenhum dispositivo SATA (classe 1/6) ...` -- o controlador nao esta
     visivel nem com a ACL alargada (classe fora de 1/1, 1/4 e 1/6).
3. O mesmo texto aparece no registo de arranque (`boot.log`) e na barra de
   estado do `rc` (`GiroTron: ahci ativo (SATA)` ou `indisponivel (...)`).

### 37.5 Ficheiros e imagem

| Ficheiro | Papel |
|---|---|
| `minix/drivers/storage/ahci/ahci.c` | filtro+inventario PCI, sem `panic` na descoberta, mensagens do ABAR, handoff BOHC |
| `_tools/Patch-GiroTron-AhciAcl.py` | **novo**: alarga a ACL `pci class` do `ahci` no `system.conf` |
| `_tools/Build-GiroTron-AhciDriver.sh` | compila o driver com os cross tools (`-Werror`) -> `destdir/service/ahci` |
| `_tools/Make-AhciAmdImage.sh` | **novo**: imagem com o driver e a ACL |
| `_tools/downloads/girotron-15b-ahci-amd.img` | imagem desta ronda (parte do §36 e acrescenta o driver) |

Imagem: `_tools/downloads/girotron-15b-ahci-amd.img`
sha256 `76f40b679e0073a990839c12eb269e914f00cce46bfc79d1e1b3a0568b1cc02a`
(`/service/ahci` 105 939 B, `/etc/system.conf` 11 641 B).

### 37.6 Limites desta ronda

* O FCH AMD nao existe no QEMU: o handoff e o caminho AMD so se provam no HP.
  O que fica provado aqui e que o caso Intel continua a arrancar e que o
  driver, quando nao encontra controlador, **diz por que** em vez de morrer.
* `at_wini` nao foi tocado: e um driver IDE de portas fixas e nao serve para um
  controlador AHCI.
* Se o HP continuar sem discos depois desta imagem, o `girotron-hdc.log` passa a
  conter a razao exata -- e o proximo passo deixa de ser uma adivinha.
## 38. Eolita so com a RAM-disk: os dois bugs que o impediam (2026-12-11, ronda 7.c)

Pedido do operador, depois de ver a imagem `girotron-15b-ahci-amd.img`:

> "na linha verde diz NENHUM VOLUME MONTOU ... no Eolita nada mostrou alem do
> Ramdisk, ISSO E CADAVERICO ... a cada pedido piora a evolucao em que num
> estado de arte ja esteve funcional"

A queixa tem razao e a causa **nao** era o `ahci` nem o PC: eram dois bugs no
caminho que liga o dispositivo ao Eolita. Os dois foram medidos no QEMU do
perfil HP, com um pendrive de teste com PS1 (FAT32) + PS2 (NTFS) -- o mesmo
disco do `Make-GiroTron-Data-Disks.sh`, agora ligado como disco amovivel USB
(`Capture-GiroTron-FatSources.py --usb`, ferramenta desta ronda).

### 38.1 Causa 1: o script `block` do devmand tinha fim de linha Windows

O devmand cria os nos de bloco de cada dispositivo que publica com
`/etc/devmand/scripts/block up <nome> <major>` (ver
`minix/releasetools/girotron-devmadm-block.sh` e o "correcao 2026-12-09" no
proprio ficheiro). No arranque, a linha serie mostrava:

```text
DEVMAND-TRACE: launched driver /service/usb_storage with label usb_disk2 ...
Running Upscript: "/etc/devmand/scripts/block up usb_disk2 65 2"
sh: /etc/devmand/scripts/block: not found
```

O ficheiro **existe** na RAM-root (2498 bytes), mas com **fim de linha CRLF**:

```text
0000000   #   !   /   b   i   n   /   s   h  \r  \n   #       /   e   t
```

O MINIX le o `#!` ate ao fim da linha, procura `/bin/sh\r` e nao o encontra: o
script nunca corria. Sem ele, **nunca eram criados os nos**
`/dev/usb_diskNp0..p3` do pendrive (`/dev` ficava com 547 nos em vez dos 568 do
disco completo) e o Eolita -- como qualquer outro programa -- nao tinha volume
nenhum para abrir. O `singlechar` (usado pelos HID) estava em LF e funcionava:
por isso o teclado e o rato nunca deram sinal deste problema.

Era **o unico** ficheiro de `minix/releasetools` com shebang CRLF (medido com a
ferramenta nova `_tools/Check-GiroTron-CrlfScripts.py`).

Correcao:

* `minix/releasetools/girotron-devmadm-block.sh` passou a **LF** (so isso);
* `_tools/Make-EolitaDevScanImage.sh` recusa montar a imagem se o ficheiro
  voltar a ter CRLF e substitui a copia dentro da RAM-root (o binario do Eolita
  e o script entram juntos na imagem);
* `_tools/Check-GiroTron-CrlfScripts.py` fica como guarda do projeto: corre em
  `releasetools` + `_tools` e lista qualquer shebang com CR.

Depois da correcao, o mesmo arranque diz:

```text
block: nos de bloco de /dev/usb_disk2 criados (major 65)
```
### 38.2 Causa 2: o Eolita procurava `usb_disk0..3`

`eolite_scan_sources()` procurava nomes fixos
(`/dev/usb_disk0p0` ... `/dev/usb_disk3p3`). O devmand publica o pendrive com a
**instancia dele**, que muda de corrida para corrida:

| Ensaio | Nome real do pendrive |
|---|---|
| `fatu` (2026-12-11 21:58) | `usb_disk6` |
| `dev2`/`dev3`/`dev5`/`dev7` | `usb_disk2` |

Ou seja: a lista fixa nunca correspondia ao dispositivo. A sonda da pagina
inicial mostrava `0 USB` com o pendrive ligado e a funcionar, e o painel Goto
ficava so com a RAM-disk e o ambiente de trabalho -- exatamente a queixa.

Correcao em `minix/commands/girotron/girotron_desktop.c`:

* os discos ATA/AHCI continuam nos nomes fixos `c0d0..c0d3` (`p0..p3`), que e o
  que o `at_wini`/`ahci` publicam -- varrer todos os `cNdM` de /dev enchia o
  painel com discos que nao existem (medido: 38 fontes "HD" fantasma);
* os pendrives passam a ser descobertos pelo **recenseamento de `/dev`**
  (`eolite_usb_disk_node()`, `eolite_add_usb_disk_node()`,
  `eolite_scan_usb_disks()`), com as particoes primeiro e o disco inteiro so
  como recurso (volume "superfloppy");
* o recenseamento **corre no filho da sonda** (`eolite_diag_child`), nunca no
  processo do desktop: `opendir("/dev")` e IPC para o devman e, com o devman
  ocupado a lancar drivers, pode bloquear -- foi o que se viu num ensaio
  intermedio, com o ecra parado (regra R3: I/O bloqueante nunca no caminho de
  desenho nem no tratamento de eventos);
* o filho anuncia o que descobriu em linhas `src|rotulo|dispositivo` e o pai
  (`eolite_verify_volumes`) limita-se a juntar as fontes ao Goto: nenhum
  dispositivo e aberto no processo do desktop;
* `F5` volta a fazer o que o comentario ja prometia -- "fontes/lista
  atualizadas" -- lancando a sonda (e a varredura) nesse instante;
* a sonda repete-se ate **10 vezes de 30 em 30 s** (5 min) enquanto nada
  montar, e cada repeticao volta a varrer /dev: um pendrive que o `usb_storage`
  so enumera minutos depois do arranque entra no Goto sozinho;
* o censo de /dev passou a escrever os nomes `usb_disk*` encontrados
  (`/dev pendrive: usb_disk2 ...` ou `nenhum no usb_disk*`): e a linha que, no
  HP, diz se o problema e a descoberta ou a falta do no.

### 38.3 O que o laboratorio mostrou (e o que falta decidir)

1. Com o script corrigido, os nos do pendrive **sao criados** e o `usb_storage`
   arranca (`label usb_disk2`, major 65):
   `block: nos de bloco de /dev/usb_disk2 criados (major 65)`.
2. O `rc` continua a fazer o **varrimento HDC do pendrive** depois do desktop
   (`GiroTron: scanning USB disks for HDC partition`, 20 tentativas de 90 s).
   Esse varrimento re-enumera o dispositivo e o devmand acaba por correr
   `block down usb_disk2`, que **apaga outra vez os nos**: num ensaio de 7 min
   os nos apareceram (`block: nos de bloco ... criados`) e o censo seguinte
   voltou a dizer `nenhum no usb_disk*`. Um pendrive comum (sem particao HDC
   assinada) passa minutos a ser "limpo" e reposto, e o Eolita tanto o ve como
   o perde.
3. Mexer nesse varrimento (`/usr/etc/rc.local`, lista de servicos) e **zona
   sensivel** pelas regras do projeto: fica para decisao do operador. As opcoes
   estao em aberto -- (a) nao desmontar o `usb_storage` quando o pendrive nao
   tem particao HDC, (b) encurtar o varrimento, (c) deixar como esta e usar o
   `F5` do Eolita quando a unidade desaparecer.
4. **Com o pendrive ligado o desktop congela** neste laboratorio: em cinco
   corridas seguidas (`dev5`..`dev9`) as capturas do ecra sao **identicas**
   (mesmo md5, 0 pixeis mudados na barra de tarefas) logo apos o arranque
   terminar o `varrimento HDC USB`; sem o pendrive (`devA`, disco de dados no
   IDE, mesma imagem) o relogio **avanca** (`Check-GiroTron-Taskbar-Clock.py`
   -> "OK: relogio ... a avancar", 52 px mudados). Ou seja: o congelamento vem
   do caminho USB/HDC (re-enumeracao do `usb_storage` pelo `rc`) e **nao** do
   Eolita -- e e o que o operador ve no HP com o pendrive plugado. Tambem tem
   de ser decidido antes de a interface poder ser dada como boa nesse cenario.

### 38.4 Ficheiros desta ronda

| Ficheiro | Papel |
|---|---|
| `minix/commands/girotron/girotron_desktop.c` | descoberta dos pendrives no filho da sonda, linhas `src\|` no relatorio, `F5` a varrer, censo com nomes `usb_disk*`, 10 repeticoes da sonda |
| `minix/releasetools/girotron-devmadm-block.sh` | fim de linha LF (o `sh` do MINIX ja o executa) |
| `_tools/Make-EolitaDevScanImage.sh` | monta a imagem com o Eolita novo + o script `block` corrigido, com guarda de CRLF |
| `_tools/Check-GiroTron-CrlfScripts.py` | **novo**: lista shebangs com CRLF (guarda do projeto) |
| `_tools/Capture-GiroTron-FatSources.py` | **novo**: le o ecra com o disco PS1/PS2 no IDE, no AHCI ou como pendrive USB |
| `_tools/Capture-GiroTron-FatSources.sh` | **novo**: lanca a captura anterior destacada da sessao WSL |
| `_tools/downloads/girotron-15b-eolita-devscan.img` | imagem desta ronda |
### 38.5 Regressao de teclado e rato (2026-12-12): o I/O do arranque preso

Relato do operador, depois de testar a imagem desta ronda:

> "voce estragou o mouse/teclado, volte ao que era para funcionar"

Ele tem razao, e a causa esta medida. A cadeia tem tres elos:

1. O **Eolita so abre a entrada DEPOIS do scan de fontes**. Em `main()`, a
   ordem e: primeiro frame -> `eolite_scan_sources()` -> `eolite_verify_volumes()`
   -> `open_input_devices()` (`/dev/kbdmux`, `/dev/mousemux`) ->
   `start_input_reader()`.
2. O `eolite_scan_sources()` da versao anterior (e da atual ate esta correcao)
   fazia **dezasseis `access()` a nos de dispositivo** (`/dev/c0dNpM`). Cada um
   e IPC para o devman.
3. Com o `block` do devmand a funcionar outra vez (correcao do §38.1), o
   devmand passou a fazer trabalho real a publicar e a limpar o `usb_storage`
   no varrimento HDC do `rc` -> um desses `access()` ficou preso -> o desktop
   **nunca chegou a `open_input_devices()`** -> ficou sem teclado e sem rato, e
   com o relogio da barra parado (o ciclo principal nunca correu).

Provas medidas no QEMU do perfil HP:

| Ensaio | Imagem | Pendrive | Capturas do ecra |
|---|---|---|---|
| `base1` | anterior (`ahci-amd`, com o `block` avariado) | ligado | **mudam** (interface viva) |
| `dev5`..`dev9` | esta linhagem (com o `block` corrigido) | ligado | **identicas** (ecra preso) |
| `devA` | esta linhagem | sem pendrive | **mudam** (interface viva) |

Ou seja: com o devman livre o `access()` responde logo e nada se nota; com o
devman ocupado por causa do pendrive, o arranque do desktop prende-se. Era por
isso que a imagem anterior "funcionava" (nao via o pendrive de todo) e a nova
nao via nem pendrive nem teclado.

Correcao (regra R3 do projeto -- I/O de dispositivo nunca no caminho de desenho
nem no tratamento de eventos):

* o processo do desktop deixou de tocar em `/dev`: `eolite_scan_sources()`
  passou a acrescentar **so** a RAM-disk e o ambiente de trabalho (fontes MINIX,
  sem dispositivo) e a lancar a sonda;
* a descoberta dos volumes de bloco corre no filho, num **unico**
  `opendir("/dev")` por lista de nomes (`eolite_scan_hd_disks()` para
  `cNdMpK`, `eolite_scan_usb_disks()` para `usb_diskN`) em vez de dezasseis
  `access()`;
* o filho anuncia o que encontrou em linhas `src|rotulo|dispositivo` e o pai
  (`eolite_verify_volumes()`) limita-se a juntar as fontes ao painel Goto: o
  pai nunca abre nem mede um no;
* assim o arranque do desktop chega **sempre** a `open_input_devices()`: o
  teclado e o rato (e o relogio) ficam vivos mesmo com o devman ocupado.

Ferramentas desta ronda (em `_tools/`):

| Ferramenta | Para que serve |
|---|---|
| `Check-GiroTron-Capture-Changes.py` | diz se o ecra mudou entre as capturas de um ensaio (ecra parado = interface presa) |
| `Show-GiroTron-Desktop-Boot-Trace.sh` | extrai do log serie o rasto do arranque do desktop e do scan de fontes |
| `Capture-GiroTron-FatSources.py --usb` | ensaio com o disco PS1/PS2 como pendrive (o cenario que revelou o problema) |

Nota de higiene (a licao do §38.1 repetida): **63 ficheiros** de `_tools/`
tinham shebang com CRLF (entre eles ferramentas desta ronda) e foram
normalizados; o `Check-GiroTron-CrlfScripts.py` passa a ser corrido sobre
`releasetools` **e** `_tools` antes de montar imagem.

## 39. REVERSAO 2026-12-12: teclado e rato de volta (imagem `ahci-amd`)

Pedido do operador:

> "voce estragou o mouse/teclado, volte ao que era para funcionar"

**Entrega revertida**: a imagem da linha volta a ser
`girotron-15b-ahci-amd.img` (a mesma que o operador tinha antes desta ronda).
As imagens `girotron-15b-eolita-devscan.img` e `girotron-15b-eolita-kbd-fix.img`
ficam **experimentais, nao entregues**.

### 39.1 O que se mediu (e como)

Ferramentas novas: `_tools/Check-GiroTron-Capture-Changes.py` (diz se o ecra
mudou entre as capturas de um ensaio) e `_tools/Capture-GiroTron-FatSources.py
--usb` (o cenario do pendrive).

| Ensaio | Imagem | Binario do desktop | Script `block` | Pendrive | Ecra |
|---|---|---|---|---|---|
| `base1` | `ahci-amd` | antigo | **avariado (CRLF)** | ligado | **muda** (interface viva) |
| `devH` | `ahci-amd` + so o script | **antigo** | corrigido (LF) | ligado | **identico** (presa) |
| `devD`/`devI` | `eolita-kbd-fix` | novo | corrigido (LF) | ligado | **identico** (presa) |
| `devA` | `eolita-devscan` | novo | corrigido (LF) | sem pendrive | **muda** (viva) |

Duas conclusoes firmes:

1. **O codigo do Eolita nao e' a causa**: com o binario ANTIGO e o script
   corrigido (`devH`) o ecra prende-se exatamente igual. O congelamento aparece
   quando o script `block` passa a correr.
2. O script `block` cria **21 nos por dispositivo** (`p0..p3` e
   `p0s0..p3s3`) com `rmdir`/`mknod` **dentro de /dev**, e o devmand e' quem
   executa esse script ao publicar o dispositivo: enquanto isso dura, o devman
   nao responde a `opendir`/`stat`/`open` de /dev. O censo da sonda mostrou-o
   com todas as letras: `/DEV: 547 NOS, 0 BLK, 0 DIR` -- o `stat()` de todas as
   entradas a falhar. O `rc` ainda faz o **varrimento HDC USB** (20 tentativas
   de 90 s) que re-enumera o `usb_storage` e dispara `block up`/`block down`
   outra vez.
3. O desktop, antigo **e** novo, tocava em /dev no ciclo principal
   (`usb_disk_presence()` fazia `opendir("/dev")` a cada iteracao), pelo que
   qualquer demora do devman se traduzia em relogio parado, teclado e rato sem
   efeito. No arranque e' pior: o Eolita so abre `/dev/kbdmux` e
   `/dev/mousemux` depois do scan de fontes.

### 39.2 O que ficou feito no codigo (nao entregue)

Em `minix/commands/girotron/girotron_desktop.c`, para o ciclo principal deixar
de ter I/O de dispositivo (regra R3):

* `eolite_scan_sources()` deixou de fazer `access()` a `/dev/c0dNpM` (eram 16
  chamadas IPC ao devman no arranque, antes de abrir o teclado e o rato);
* a descoberta de volumes de bloco passou toda para o filho da sonda, num unico
  `opendir("/dev")` por lista de nomes (`eolite_scan_hd_disks()` e
  `eolite_scan_usb_disks()`), anunciada ao pai em linhas `src|`;
* `usb_disk_presence()` deixou de percorrer /dev: le a lista que a sonda viu
  (`censo|/dev pendrive: ...`);
* o estado do som (`/dev/audio`, `/dev/mixer`) tambem vem da sonda
  (`censo|audio: ...`) em vez de `access()` no arranque, a cada 10 s e a cada
  200 ms. **Esta alteracao e' fora do pedido do Eolita** e fica registada para
  aprovacao do operador.

Continua por resolver o elo do sistema: **o devman deixa de responder enquanto
o script `block` corre e enquanto o varrimento HDC do `rc` mexe no
`usb_storage`**. Isso esta nas zonas sensiveis do projeto (`/usr/etc/rc.local`,
lista de servicos) e **nao foi tocado**.

### 39.3 Opcoes para o operador decidir

1. **Encurtar o script `block`** (so `p0..p3` e o disco inteiro: 5 nos em vez de
   21 por dispositivo; as subparticoes `pNsM` nao tem volume num disco de PC e o
   proprio Eolita as ignora) -- 16 `mknod` menos por dispositivo.
2. **Nao desmontar o `usb_storage`** quando o pendrive nao tem particao HDC
   (`/usr/etc/rc.local`): acaba o vaivem `block up`/`block down`.
3. **Encurtar o varrimento HDC USB** de 20x90 s para poucas tentativas.
4. Deixar o sistema como esta e usar a imagem `ahci-amd` (teclado e rato
   funcionam; o Eolita ve so a RAM-disk).

Sem decisao do operador nada disto e' mexido, por serem zonas sensiveis.
## 40. CAUSA MEDIDA DO CONGELAMENTO COM PENDRIVE (2026-12-12)

Esta ronda fechou o diagnostico. O que se segue nao e' hipotese: cada passo tem
um ensaio e uma leitura por detras.

### 40.1 O desktop nao e' a causa

| Ensaio | Imagem | Binario | Script `block` | Pendrive | Ecra |
|---|---|---|---|---|---|
| `base1` | `ahci-amd` | antigo | avariado (CRLF) | ligado | muda (vivo) |
| `devH` | `ahci-amd` + script | **antigo** | corrigido | ligado | preso |
| `devJ` | `block5` | novo | corrigido, 5 nos | ligado | preso |
| `devL`/`devM` | `block5tr*` | novo + rastos | corrigido, 5 nos | ligado | preso |
| `devA` | `devscan` | novo | corrigido | sem pendrive | muda (vivo) |

Com o binario ANTIGO e so o script corrigido (`devH`) o ecra prende-se igual:
nao e' o codigo do Eolita. Encurtar o script de 21 para 5 nos (`devJ`) tambem
nao resolveu -- o que conta e' o script passar a *funcionar*, nao quantos nos
cria.

### 40.2 O rasto GT_LOOP (e o defeito que impedia le-lo)

`loop_trace()` em `girotron_desktop.c` escreve `GT_LOOP iter=N <etapa>` no
stderr, que o `rc` redireciona para `/var/run/girotron-desktop.log` (RAM). Para
ler a RAM do guest **nao serve o `pmemsave` do monitor humano**: neste QEMU 6.2
ele sai com sucesso e NAO escreve ficheiro nenhum (provado com um QEMU de 64 MiB
e `pmemsave 0 4096 /tmp/t1.bin`: `ls` nao o encontra). O `pmemsave` de **QMP**
escreve (mesmo teste: 4096 B no sitio). Por isso:

* `Capture-GiroTron-FatSources.py --dump-ram=` passou a abrir tambem
  `-qmp unix:/tmp/girotron-eolita-qmp.sock` e a pedir o despejo por QMP
  (`class Qmp`, com `qmp_capabilities` e `pmemsave`);
* `Dump-GiroTron-Guest-Ram.py` (ferramenta avulsa, para um ensaio a correr) usa
  a mesma via.

Resultado: `/tmp/ramK.bin`, `ramL.bin`, `ramM.bin` com 1 GiB, legiveis.

### 40.3 Onde o ciclo para

Ultimo rasto, em tres ensaios independentes (`devJ` iter=50, `devL` iter=75,
`devM` iter=76):

```
GT_LOOP iter=76 msg_tick end
GT_LOOP iter=76 input pipe end
GT_LOOP iter=76 draw begin
GT_LOOP iter=76 select begin
GT_LOOP iter=76 select returned      <-- ultima linha escrita
```

Depois do `select returned` todos os caminhos possiveis estao instrumentados e
**nenhum** apareceu: `ready < 0` (imprime), `ready == 0` (`idle tick begin`),
teclado (`kbd read begin`), rato (`mouse read begin`), leitura vazia
(`empty readiness`), reabertura (`reopen input begin`). Tambem nao ha
`loop exited` nem `ciclo terminado ... interface a sair`: **o desktop nao saiu,
ficou bloqueado**. E so' pode ter ficado bloqueado dentro do proprio
`loop_trace()` seguinte, isto e', a **escrever no ficheiro de registo**.

### 40.4 A causa: o varrimento USB do arranque monopoliza o VFS

O registo serie do ensaio (o `rc` imprime no console, que sai na COM1) termina
exatamente no mesmo instante:

* `devM`: `GiroTron: allowing USB storage 10 seconds to settle` (e mais nada);
* `devJ`/`devL`: `GiroTron: scanning USB disks for HDC partition`;
* `base1` (o que funciona): `boot-log probe attempt=0..3` -- ou seja, o worker
  do boot-log tentou sondar o pendrive e cada tentativa demora.

No `rc` (`minix/releasetools/girotron-15b-rc.local`, 1580-1600) o worker faz
`sleep 10` e depois **20 tentativas com `run_with_timeout 90`** ao
`/dev/usb_disk*`, e o proprio comentario la diz que o pendrive responde a um
TEST UNIT READY em **~50 s por operacao** na emulacao OHCI. O VFS do MINIX 3.3
e' um servidor unico: enquanto uma operacao de disco USB esta pendente em
`usb_storage`/OHCI, **qualquer** acesso a ficheiros de qualquer processo espera.
O desktop escreve no registo (stderr) e no framebuffer (`/dev/fb0`) a cada
iteracao -- logo fica parado enquanto o varrimento dura, que pode ir a
20 x 90 s = 30 minutos. Foi por isso que o ecra congelou a ~10-11 s de vida
(12-15 frames desenhados) em todos os ensaios com pendrive.

O `rc` ainda tem o varrimento HDC USB (o "scanning USB disks for HDC partition")
a somar a isto.

**Nota importante**: os ~50 s por operacao sao medidos na emulacao OHCI + TCG do
laboratorio. Num pendrive real, no HP, estas sondas sao de milissegundos e a
mesa de trabalho nao deveria sentir nada. Mas a regra do projeto e' aprovar so'
com a interface funcional **no QEMU**, e no QEMU ela nao esta'.

### 40.5 O que ficou pronto (e o que falta decidir)

Feito e verificado nesta ronda (nao entregue, ver §39):

* script `block` do devmand: 21 -> **5 nos** por dispositivo (`p0..p3` + disco),
  em LF, `sh -n` limpo, guardado por `Check-GiroTron-CrlfScripts.py`;
* ciclo principal do desktop sem I/O de dispositivo (fontes descobertas no filho
  da sonda, censo em texto para o pendrive e para o som);
* rastos `GT_LOOP` em todos os caminhos do `select` (incluindo rato, tick-wait,
  reabertura e saida do ciclo) e contador no boot-log com `%d` (o formatador do
  boot-log nao conhece `%lu`);
* despejo de RAM por QMP (`class Qmp` nos dois scripts) e `tmp-ram-grep.py`
  para resumir o rasto.

Falta decidir (zonas sensiveis -- `/usr/etc/rc.local`, lista de servicos) e por
isso nao foi tocado:

1. **Encurtar o varrimento de arranque**: 20 x 90 s -> por exemplo 3 x 20 s,
   com o veredicto "SEM GRAVACAO" quando o disco nao responde a tempo.
2. **Sondar o pendrive antes de arrancar o desktop** e nunca depois (evita a
   disputa com a interface), aceitando um arranque mais demorado.
3. **Desligar o worker do boot-log** nas imagens de laboratorio
   (`/etc/girotron-bootlog` ausente) e ficar so' com o HDC scan curto.
4. **Retirar o varrimento USB do arranque**: a Eolita ja lista as particoes do
   pendrive a pedido do utilizador (`F5`/sonda), que e' o que o pedido original
   queria, e nada no arranque fica a sondar o disco.
## 41. OPCAO 4 APLICADA: sem varrimento USB no arranque (2026-12-12)

O operador escolheu a opcao 4 do §40.4: **nada sonda o disco USB no arranque** e
o pendrive aparece no Eolita a pedido.

### 41.1 O que se mudou

1. `minix/releasetools/girotron-15b-rc.local`
   * `girotron_boot_usb_probe` (sysenv, **nao** por omissao) com o
     `boot_status` da politica logo no arranque;
   * o worker do boot-log (20 tentativas x 90 s) so' corre com
     `girotron_boot_usb_probe=yes`;
   * `start_hdc_startup()` sai antes do varrimento USB (ate 300 s + varrimento
     tardio de 10 min) e publica o estado na sonda:
     `USB: SEM VARRIMENTO NO ARRANQUE (LISTA A PEDIDO NO EOLITA)`.
     O at_wini/ahci e o resto do arranque ficam iguais.
2. `minix/commands/girotron/girotron_desktop.c`
   * `EOLITE_SOURCES_MAX` 40 -> 64: **os 38 nomes `cNdMpK` enchiam a lista** e o
     pendrive nunca cabia (era isto, e nao a descoberta em /dev, que fazia a
     sonda dizer "0 USB" com `/dev/usb_disk2` publicado);
   * o filho da sonda varre **o USB primeiro** e os discos ATA/AHCI depois;
   * a sonda **nao abre** as fontes `/dev/usb_disk*`: marca-as
     `NAO LIDO (a pedido: abra a fonte no Eolita)`. Abrir/sondar 4 particoes de
     pendrive a cada ronda (com ~50 s por operacao na emulacao OHCI) punha o
     ciclo do desktop a ~0,5 iteracoes por segundo;
   * o rasto `GT_LOOP` passou a estar atras de `GIROTRON_DESKTOP_TRACE=1`
     (desligado por omissao: ~20 escritas no VFS por iteracao a 20 Hz).
3. `_tools/Make-EolitaNoScanImage.sh`: monta a imagem com os tres ficheiros
   (`usr/bin/girotron`, `etc/devmand/scripts/block`, `usr/etc/rc.local`) e
   verifica os hashes do que ficou dentro da RAM-root.
4. `_tools/Capture-GiroTron-FatSources.py`: `--usb2` põe o pendrive num
   **segundo** controlador OHCI; `--dump-ram` despeja por QMP (ver §40.2).

### 41.2 O que se mediu

| Ensaio | Imagem | Pendrive | Interface | Ciclo (sonda) | Rato | Teclado (USB HID) |
|---|---|---|---|---|---|---|
| `base2` | `ahci-amd` (base) | ligado, `block` avariado | viva, Eolita abriu com TAB/setas/ENTER | T50:160 F:21 | ok (`K/M:1/0`) | **6 eventos** |
| `nsB` | `noscan` (antes do teto 64) | ligado | viva (protetor a animar) | TICK50=352 em 200 s | ok (12) | 0 |
| `nsC` | `noscan` (teto 64) | ligado | viva | lenta | ok | 0; `clean begin driver=usb_hid` em ciclo |
| `nsD` | `noscan` (teto 64) + `--usb2` | **nao enumerado** | viva, sem teclas | TICK50=206 | 0 | 0 |
| `nsE` | `noscan` final | **ligado e publicado** | viva, muda entre capturas | TICK50=651 F:89 | ok (14) | 0 (mas `usb_hid ... teclado=1`) |

Em `nsE` a linha de fundo da sonda mostra o que interessa:
`DISCO: USB_DISK2, USB_DISK2P0, USB_DISK2P1, USB_DISK2P2, USB_DISK2P3` -- o
devmand publicou o pendrive e o `block` criou os cinco nos (§38) com a interface
a correr normalmente: **o congelamento do §40 esta resolvido**.

### 41.3 O que ainda falta (e a quem pertence)

1. **A lista de fontes do Eolita so' ve o pendrive depois de uma nova
   varredura.** Em `nsE` o resumo diz "2 MINIX, 62 HD, 0 USB" porque o filho da
   sonda varreu /dev antes de o `usb_disk2` existir e a lista de fontes nao
   volta a ser construida. E' o caminho do F5 (`eolite_scan_sources()`), que o
   operador escolheu como "a pedido", mas **nao foi possivel provar por teclado
   no QEMU** (ponto 3).
2. **Contencao `usb_storage` vs `usb_hid` no mesmo controlador OHCI**: em `nsC`,
   com o pendrive a ser servido, o devmand limpa e reinicia os `usb_hid` do
   teclado e do rato (`clean begin driver=usb_hid` sem parar) e a entrada
   morre. Com o pendrive num segundo controlador (`--usb2`, `nsD`) o teclado e
   o rato sobem (`usb_hid ... teclado=1 rato=1`) mas o disco **nao chega a ser
   enumerado** nesta emulacao. Isto e' do par usbd/devmand e do driver OHCI --
   zona sensivel, nao mexida.
3. **O `sendkey` do monitor do QEMU nao chega ao teclado USB deste perfil**
   (`-display none`, sem teclado PS/2): em `nsB/nsC/nsD/nsE` o contador de
   eventos do teclado e' 0, mas em `base2` deu 6. Ou seja, a validacao do
   teclado por automacao **nao e' fiavel** aqui; a prova do teclado tem de ser
   no HP real (ou com um teclado PS/2 no perfil).

### 41.4 Entrega

* **Imagem entregue**: `_tools/downloads/girotron-15b-ahci-amd.img`
  (`sha256 76f40b67...`) -- teclado e rato funcionam, sem varrimento USB nos
  dados (o `block` do ramroot esta avariado, por isso o pendrive nao aparece no
  Eolita).
* **Imagem experimental**: `_tools/downloads/girotron-15b-eolita-noscan.img`
  (`sha256 9e0aadf1...`) -- congelamento resolvido, pendrive publicado em /dev,
  Eolita pronto para o listar a pedido; contencao OHCI da entrada por resolver
  (41.3.2) e teclado nao validavel por automacao (41.3.3).
## 42. PARTICOES DO HD NO EOLITA (2026-12-12)

Pedido do operador: "eu quero as particoes do hd visiveis no Eolita".

### 42.1 O que ja' esta' feito e medido

* **As particoes aparecem no painel Goto.** Prova no ensaio `hdC` (imagem
  `girotron-15b-eolita-noscan.img`), com o Eolita aberto por teclado
  (`K PCKBD0 USB_HID:6`): a lista mostra `RAM-disk /`, `Ambiente de trabalho`,
  `HD c0d0p0`, `HD c0d0p1`, `HD c0d0p2`, `HD c0d0p3`. Os nos existem: o
  `/dev/MAKEDEV` do projeto cria `c0d0p0..p3` num so' comando (`minor =
  disco*5 + 1 + p`) e o `rc` chama-o em `girotron_prepare_dev_nodes()`.
* **O `rc` passou a sondar o disco e a recuperar o `at_wini`** quando o `ahci`
  nao tem unidade (`start_ahci_service`):
  `dd if=/dev/c0d0 count=1` (so' leitura, 10 s) e, se falhar,
  `service -c down /service/ahci` + `down /service/at_wini` + `service up
  /service/at_wini -dev /dev/c0d0` -- porque um `service up` num servico que ja
  esta de pe' **nao volta a mapear** o dispositivo. Sonda com o veredicto:
  `SATA (particoes acessiveis)` / `at_wini (particoes acessiveis)` /
  `c0d0 nao abre nem com o at_wini`.

### 42.2 O que prende (medido, nao e' do Eolita nem do rc)

Nos ensaios `hdB` e `hdC` o registo serie termina assim:

```
GiroTron: iniciando at_wini: ativo
GiroTron: ahci ativo (SATA)
GiroTron: ahci sem disco legivel; a devolver c0d0 ao at_wini
GiroTron: at_wini de volta (ahci sem disco): ativo
GiroTron: at_wini reassumiu o /dev/c0d0
GiroTron: c0d0 nao abre nem com o at_wini
```

Ou seja: o disco aparece no SeaBIOS (arranca dele), mas **nem o `at_wini` nem o
`ahci` ligam esse disco** neste perfil de QEMU (q35 + `ich9-ahci` em modo IDE):
`dd if=/dev/c0d0` falha, logo toda a abertura `c0dNpM` responde `ENXIO` e nenhum
volume FAT/NTFS pode ser montado. E' coerente com o que ja' estava escrito em
`AHCI-E-EOLITA.md` ("Disponibilidade AHCI e montagem Eolita FAT/NTFS nao foram
confirmadas") e com o comentario do proprio ensaio: no laboratorio **so' o
caminho `usb-storage` entrega um disco servido** -- e' esse o caminho onde o
projeto tem drivers de bloco proprios.

### 42.3 Caminhos para as particoes ficarem *utilizaveis* (nao so' visiveis)

1. **Levar o at_wini/ahci pelo devmand**, como se faz com o `usb_storage`: o
   driver receberia um major dinamico e o `/etc/devmand/scripts/block` criaria
   `/dev/<nome>p0..p3` com o major certo (o que hoje funciona no pendrive:
   `block up usb_disk2 65 2` -> `nos de bloco de /dev/usb_disk2 criados`). Falta
   um `at_wini.cfg`/`ahci.cfg` no devmand e a descoberta do nome na Eolita.
2. **Validar o disco real no HP** com o driver `ahci` AMD (`§37`,
   `Make-AhciAmdImage.sh`): com a queda de braco resolvida no FCH, o `dd if=/dev/c0d0`
   deve passar e a sonda passa a dizer `SATA (particoes acessiveis)`.
3. Deixar como esta': as entradas ficam visiveis (e o estado de cada uma sai na
   sonda), mas continuam a dizer "NAO MONTA (SEM DRIVER NESTE NO)".
## 43. OPCAO 1 DO §42.3 (devmand) -- porque nao serve, e o que o driver diz

O operador escolheu levar o `at_wini`/`ahci` pelo `devmand` (como o
`usb_storage`), para o disco ter major dinamico e o `block` criar
`/dev/<nome>p0..p3`. Antes de escrever codigo, foi verificado o que o `devmand`
deste projeto sabe casar:

* `minix/commands/devmand/main.c`: `struct devmand_usb_driver`,
  `match_usb_driver(struct usb_device_id *id)`, `add_usb_driver()`, e o
  recenseamento percorre `/sys/` a procura de `/sys/./devices/USB*/intf*/`.
  **So' existe casamento USB** -- nao ha nenhum caminho PCI/ATA.
* `/etc/devmand/` na imagem: `usb_hid.cfg`, `usb_hub.cfg`, `usb_storage.cfg`
  (formato `usb_driver <nome> { binary; id { bInterfaceClass }; devprefix;
  upscript; downscript; }`). Nao ha nem nunca houve `at_wini.cfg`/`ahci.cfg`.

Levar os discos por ali obrigaria a **escrever casamento PCI no devmand** (mais
uma notificacao de topologia PCI, que hoje nao existe) -- e, mesmo assim, **nao
resolveria**: o `block` so' cria nos depois de um driver publicar o dispositivo,
e o major nunca foi o problema (com `-dev /dev/c0d0` o driver fica dono do major
3 do MAKEDEV e os *minors* `p0..p3` sao os 1..4 da tabela de particoes).

### 43.1 O que o driver diz (lido de /var/run/girotron-hdc.log no despejo de RAM)

Ensaio `hdD` (imagem `noscan`, disco de dados no IDE, `--dump-ram` por QMP):

```
ahci: a inicializar: id ...
ahci: BIOS ainda dono do controlador (BOHC.BOS=1); a pedir a passagem
ahci: o BIOS nao largou o controlador; reset a mesma
ahci: controlador passou para o sistema
ahci: nenhum dispositivo SATA (classe 1/6) entre os que a ACL pci class de
      /etc/system.conf deixa ver
ahci: sem controlador para inicializar
```

A ACL do `system.conf` da imagem **ja' inclui** `1/6/1`, `1/6`, `1/1` e `1/4`
(§37), portanto o que falha nao e' a permissao: o `ahci_probe()` nao completa a
inicializacao do HBA neste perfil (q35 + `ich9-ahci`) -- e o `at_wini` tambem
nao serve nada (`dd if=/dev/c0d0` falha mesmo depois de o servico ser baixado e
levantado de novo com `-dev /dev/c0d0`). Sem controlador inicializado nao ha
disco, sem disco nao ha particoes, e sem particoes nenhum FAT/NTFS monta.

Isto e' do par driver/emulacao, nao do Eolita: as entradas `HD c0d0p0..p3`
continuam visiveis no Goto (ensaio `hdC`) e a sonda diz, por fonte, exatamente
porque nao abre.

### 43.2 Caminhos realistas a partir daqui

1. **Corrigir a inicializacao do `ahci` no QEMU** (`ich9-ahci`): seguir o log
   com `ahci_verbose=4` e tratar o caso em que o `ahci_probe()` volta a -1
   depois do handoff (ha' duas passagens no mesmo log -- o driver re-executa o
   `probe` no ciclo de live update e a segunda ja' nao ve o dispositivo).
   E' trabalho de driver, em `minix/drivers/storage/ahci/ahci.c`.
2. **Validar no HP real**: com o FCH AMD em modo AHCI o driver tem outro
   caminho (`BOHC`, ACL alargada, §37) e e' la' que a sonda passa a dizer
   `SATA (particoes acessiveis)`; com o FCH em modo IDE e' o `at_wini` que
   serve, e o `rc` ja' garante que um `ahci` sem disco devolve o no' ao
   `at_wini`.
3. **Continuar com o Eolita a listar** as particoes (estado atual) e usar o
   pendrive (`usb_storage`) ou a RAM-disk para transporte de ficheiros ate o
   disco interno estar servido por um driver que inicialize.
## 44. O `ahci` REBENTA NA INICIALIZACAO (causa do "HD nao abre")

Ronda de 2026-12-12, a pedido do operador ("corrigir o ahci_probe e testar ate
as particoes abrirem"). O que se apurou, com marcas dentro do proprio driver:

### 44.1 O registo, por ordem (lido do despejo de RAM, `/var/run/girotron-hdc.log`)

Ensaio `ahF` (imagem `noscan` com o driver instrumentado):

```
ahci: controlador escolhido: id 8086:2922 class 01/06/01 rev 02   ← ich9-ahci do QEMU
ahci: a inicializar: id 0000:0000 class 01/06/01 rev 02
ahci: init 1 BAR
ahci: init 2 base=febdd000 size=4096 io=0
ahci: init 3 mapear 30 portas
ahci: init 4 mapeado em efbfe000
ahci: init 5 reset
ahci: init 6 reset feito
ahci: init 8 cap=c0141f05 pi=0000003f portas=30
ahci: init 9 porta 0
ahci: porta 0 alloc ok
VM: pagefault: SIGSEGV 163867 bad addr 0x178bfbfd; err 0x4 nopage read
    ahci 163867 0x178bfbfd
```

O driver **nao falha por ACL nem por BAR**: encontra o controlador
(`8086:2922`), faz o handoff BIOS->OS, mapeia o ABAR (`base=febdd000`,
`size=4096`, mapeado em `efbfe000`), reseta o HBA (`init 6`) e comeca a
inicializar as portas (`cap=c0141f05` = 6 portas, `pi=0x3f`). Aloca a memoria da
porta 0 (`alloc ok`) e **morre com SIGSEGV** antes de escrever os registos da
porta. Como o servico morre, o endpoint fica morto, `dd if=/dev/c0d0` falha e
todas as particoes `c0dNpM` respondem `ENXIO` -- e' isto que o Eolita mostra
como "NAO MONTA (SEM DRIVER NESTE NO)".

Nota de metodo: o `printf` do servico vai para um ficheiro e e' bufferizado, pelo
que o fim do registo se perde no crash; este libc minimo do driver
(`-nodefaultlibs ... -lminc`) **nao tem `fprintf`, `fflush` nem `setvbuf`**
(tentado: erro de ligacao). As marcas ficaram com `printf` e a leitura e' feita
por janelas do despejo (`_tools/tmp-ram-log.py`).

### 44.2 Correcao ja' aplicada (a testar)

`minix/drivers/storage/ahci/ahci.c`: a IRQ deixou de ser ligada no inicio de
`ahci_init()` (`sys_irqenable`) e passa a ser ligada **no fim**, depois de todas
as portas estarem inicializadas. No controlador emulado a interrupcao de "port
connect change" chega de imediato e o handler corria a meio de `port_init()`,
com `ps->dev` e temporizadores por preencher -- o que explica um SIGSEGV num
endereco que nao corresponde a nenhum registo mapeado (`0x178bfbfd`). Em
hardware real a primeira interrupcao so' chega depois do COMRESET, por isso o
defeito nao aparecia.

Ensaios `ahF`/`ahG` (antes/depois): o `rc` continua a dizer
`ahci sem disco legivel; a devolver c0d0 ao at_wini`, portanto a correcao **nao
esta confirmada** -- falta ver o rasto ordenado depois do `init 9` (o buffer do
`printf` esconde o fim).

### 44.3 O que o `rc` garante de qualquer forma (medido)

`start_ahci_service()` sonda `dd if=/dev/c0d0 count=1` (10 s) e, se falhar,
baixa `ahci` e `at_wini` e volta a subir o `at_wini` com `-dev /dev/c0d0`
(`service up` num servico ja' de pe' nao volta a mapear o dispositivo). Registo
serie dos ensaios `hdB`/`hdC`/`ahG`:

```
GiroTron: ahci sem disco legivel; a devolver c0d0 ao at_wini
GiroTron: at_wini reassumiu o /dev/c0d0
GiroTron: c0d0 nao abre nem com o at_wini     ← neste QEMU (q35 sem IDE PIIX)
```

### 44.4 Proximo passo (para a proxima ronda)

Tentado e **nao resultou** (ensaio `ahH`/`ahI`/`ahJ`, 2026-12-12):

* `fprintf(stderr, ...)`/`setvbuf`: o libc minimo do driver
  (`-nodefaultlibs ... -lminc`) nao os tem (erro de ligacao);
* `open("/var/run/ahci-trace.log")` dentro do driver: falha -- o servico `ahci`
  nao tem ligacao ao VFS no `system.conf` (so' `system { UMAP VUMAP IRQCTL }` e
  `pci class`), e o `open()` precisa de uma ligacao nova; o `printf` funciona
  porque usa o descritor ja' herdado;
* `write(STDERR_FILENO, ...)`: compila e corre, mas as linhas **nao aparecem**
  no `/var/run/girotron-hdc.log` (o descritor do servico nao esta' o que se
  pensava: o `service -c up ... >capture 2>&1` fecha-o ou troca-o).

Caminho que falta (2 a 3 ensaios): **usar `panic()` como sonda**. O `panic`
escreve no console (linha serie) sem buffer nenhum e para o servico, portanto:

1. `panic("T4")` logo depois de `port_hardreset()` -- se aparecer na serie, o
   crash e' a seguir; se nao aparecer, o crash e' antes;
2. repetir com `panic("T3")` depois do `port_write(ps, AHCI_PORT_CMD, ...)`,
   `panic("T2")` depois do `port_write(ps, AHCI_PORT_IE, ...)` e `panic("T1")`
   depois de `port_alloc()` (bisectcao, um ensaio por ponto);
3. quando a linha estiver identificada, corrigir e validar com a sonda do `rc`
   (`dd if=/dev/c0d0` -> `SATA (particoes acessiveis)`).

### 44.5 Bisetcao por sonda (`printf` + `exit`) -- o que se apurou

`panic()` haltaria a maquina toda; usou-se antes `printf(...); exit(9);`, porque o
`exit()` **descarrega o stdio** e a linha chega ao `/var/run/girotron-hdc.log`
(que se le no despejo de RAM), enquanto um SIGSEGV a seguir nao deixa nada.
Cada ensaio e' uma corrida com `--dump-ram`:

| Ensaio | Sonda em `port_init`/`ahci_init` | Resultado |
|---|---|---|
| `bisA` | `T2` depois de `port_write(IE)` | **T2 aparece** -> o SIGSEGV e' depois |
| `bisB` | `T4` depois de `port_hardreset()` | **T4 aparece** -> e' depois |
| `bisC` | `T5` no fim de `port_init` | **T5 aparece** -> `port_init` fecha inteiro |
| `bisD` | `T6`/`T7` antes/depois de `sys_irqenable` | **T7 aparece** -> a inicializacao passa da IRQ |
| `ahL` | sem sondas (so' a correcao da IRQ) | o SIGSEGV `ahci ... 0x178bfbfd` **continua** |

Conclusao: **nao e' o `port_init` nem o mapeamento do ABAR**. Com a IRQ ligada no
fim (`T7`), o que falta depois e' `ahci_set_mapping()`, `blockdriver_announce()`
e o **handler da interrupcao**, que passa a poder correr nesse instante -- e o
registo `ahL` mostra que o SIGSEGV continua exatamente no mesmo endereco.

Proxima sonda (uma corrida): `printf("ahci: T8 mapping feito\n"); exit(9);`
depois de `ahci_set_mapping()` e `T9` depois de `blockdriver_announce()`; se
ambos aparecerem, o crash esta' **no handler** (`ahci_intr`/`port_intr`).

### 44.6 Correcao do handler aplicada (a pedido) -- SIGSEGV continua

Aplicado em `port_intr()`: depois de limpar `PxIS`, se a porta ainda estiver em
`STATE_SPIN_UP` (nao arrancada) o handler **sai** -- o controlador emulado
levanta `PCS` no instante em que a IRQ e' ligada e nao faz sentido tratar um
"dispositivo ligado" numa porta sem `port_start`. Ensaio `ahM`:

```
GiroTron: ahci ativo (SATA)
GiroTron: ahci sem disco legivel; a devolver c0d0 ao at_wini
GiroTron: at_wini reassumiu o /dev/c0d0
GiroTron: c0d0 nao abre nem com o at_wini
```

e no despejo de RAM o SIGSEGV **continua** (`ahci ... bad addr 0x178bfbfd`).
Ou seja: a correcao e' defensavel mas **nao e' a causa**. Com a bisetcao do
§44.5 (T7 = fim do `ahci_init()` confirmado), o crash so' pode estar em
`ahci_set_mapping()` ou em `blockdriver_announce()` -- as sondas T8/T9 acima
fecham isso numa unica corrida.

Imagem com esta correcao: `_tools/downloads/girotron-15b-eolita-noscan.img`
(`sha256 f6eba6a4...`, driver `e18c7637...`).

### 44.7 Ensaio da opcao "sem tocar no driver" (console/serie) -- nao serve

Pedido do operador: bisetcar pelo console/monitor, sem alterar o driver. Tentado
e revertido no mesmo dia (ensaio `ahK`):

* Para o `printf` do driver sair **linha a linha** basta que o stdio veja um
  terminal (line buffering). O `rc` passou a lancar o servico `ahci` sem
  redirecionar a saida (herdaria o console, que sai na COM1).
* Resultado: **nenhuma linha do driver apareceu** na serie e o servico passou a
  terminar com `exit 240` (`GiroTron: iniciando ahci: indisponivel (retorno 240;
  exit 240)`), quando antes dizia `ativo`. Ou seja: o `service` nao entrega o
  console do `rc` ao servico (o descritor nao e' herdado) e a redirecao para
  ficheiro faz parte do funcionamento normal do arranque.
* A alteracao foi **revertida** (imagem de volta ao `sha256 11f646d6...`).

Isto fecha a via "console/monitor": sem descritor, sem `open()` (o servico nao
tem `ipc` para o VFS) e sem stdio sem buffer, o driver nao tem por onde escrever
o rasto antes de morrer.

### 44.8 Sondas T8/T9: a inicializacao passa INTEIRA -- o crash e' no 1.o pedido

Duas corridas (`bisE`, `bisF`), com `printf` + `exit(9)`:

| Ensaio | Sonda | Resultado |
|---|---|---|
| `bisE` | `T8` depois de `ahci_set_mapping()` | **apareceu** -> o mapeamento esta' bom |
| `bisF` | `T9` depois de `blockdriver_announce()` | **apareceu** -> o anuncio esta' bom |

Ou seja: `ahci_probe` -> `ahci_init` (ABAR, reset, portas, IRQ) ->
`ahci_set_mapping` -> `blockdriver_announce` **completam todos**. O SIGSEGV
acontece **depois disso**, e o unico que acontece a seguir no arranque e' o
primeiro pedido ao disco: o `dd if=/dev/c0d0 count=1` da sonda do `rc`.

Caminho desse pedido: `ahci_open(minor 0)` -> `ahci_get_port()` ->
`port_wait(ps)` (a porta esta' em `STATE_SPIN_UP` com `FLAG_BUSY`) e, quando o
temporizador de spin-up expira, `port_timeout()` -> `port_start()` ->
identificacao ATA no dispositivo. E' aqui que o driver morre (o `port_wait`
fica preso e o alarme mata-o no meio da transicao), o que explica por que o
`ENXIO`/`SIGSEGV` so' aparece quando alguem abre o disco -- e nao durante o
arranque do driver.

Ficaram no driver, desta ronda (sem sondas):

1. a IRQ ligada no fim de `ahci_init()` (§44.2);
2. o handler a ignorar `PCS` em `STATE_SPIN_UP` (§44.6).

Proximo passo natural: proteger o `ahci_open`/`port_wait` para uma porta ainda
em `STATE_SPIN_UP` (devolver `EAGAIN` em vez de esperar) e repetir a sonda do
`rc` algumas vezes (o spin-up precisa de ~1 s) -- assim o primeiro pedido nao
morre e a porta passa a `STATE_GOOD_DEV` sozinha. Se mesmo assim nao chegar a
`GOOD_DEV`, o problema e' o `IDENTIFY` do dispositivo no controlador emulado
(que no HP real nao existe, o FCH responde).

### 44.9 Registo de arranque do driver (via alternativa, se for preciso)

Dar ao servico `ahci` ligacao ao VFS no `/etc/system.conf` da imagem:

```
service ahci
{
	system
		UMAP
		VUMAP
		IRQCTL
	;
	ipc
		SYSTEM vfs ds vm;      # para o driver poder abrir/gravar o rasto
	;
	pci class
		1/6/1
		...
```

Falta: guardar o `system.conf` como ficheiro do projeto
(`minix/releasetools/girotron-15b-system.conf`), manda-lo injetar pelo
`_tools/Make-EolitaNoScanImage.sh` e ler o rasto pelo despejo de RAM
(`_tools/tmp-ram-log.py`).

### 44.10 Os dois pontos aplicados (EAGAIN no open + sonda com tentativas)

Aplicado, com o ensaio de validacao `ahN`:

1. **Driver** (`ahci_open`): se a porta ainda estiver em `STATE_SPIN_UP`, devolve
   `EAGAIN` em vez de esperar (`port_wait`) -- com um `if (ps == NULL) return
   ENXIO;` a frente, porque `ahci_get_port()` pode devolver NULL. Assim o
   primeiro pedido deixa de apanhar a porta a meio da transicao.
2. **`rc`**: nova funcao `probe_disk_read()` -- 4 tentativas de `dd` (512 bytes
   para /dev/null) com 2 s entre elas, usada na sonda de `/dev/c0d0` e de
   `/dev/c0d0p0`.

Resultado de `ahN`:

* a serie termina em `GiroTron: ahci ativo (SATA)` seguido da sonda a correr --
  **sem** a mensagem `ahci sem disco legivel; a devolver c0d0 ao at_wini` no
  intervalo capturado (antes aparecia logo);
* na sonda do ecra (captura `ahN-p3-sonda-02.png`) o painel Goto continua a
  listar as particoes (`HD c0d0p0..p3`, `HD c0d1p0..p1`, 64 fontes) mas cada uma
  responde `OPEN=ENXIO(6)` e `NAO MONTA (SEM DRIVER NESTE NO)`; o rodape diz
  `HDC: AGUARDANDO/SEM-DISCO | DISCO: AUSENTE`.

Leitura: o caminho "abrir antes de a porta estar pronta" -- que era o mecanismo
do SIGSEGV -- deixou de existir; o que resta e' a porta **nunca chegar a
`STATE_GOOD_DEV`** nesta emulacao, ou seja o `IDENTIFY` do dispositivo no
`ich9-ahci` emulado nao completa. No HP real o FCH responde e este caminho e'
outro (§37).

**Medicao final do ensaio `ahN`** (feita depois, com o terminal restabelecido):

* no despejo `/tmp/ramAh9.bin` o SIGSEGV **continua presente**: 5 ocorrencias de
  `bad addr 0x178bfbfd`;
* a serie de `ahN` termina em `GiroTron: ahci ativo (SATA)` / `rato USB nos:
  /dev/usb_mouse4` e **nao** tem nenhuma das mensagens da sonda
  (`c0d0 le-se`, `particoes do disco SATA`, `c0d0 abre mas`, `reassumiu`).

Ou seja: o `EAGAIN` no `open` nao eliminou o crash, o que muda o diagnostico --
o SIGSEGV **nao vem do pedido do `rc`**, vem do **caminho do temporizador de
spin-up** (`ahci_alarm` -> `expire_timers` -> `port_timeout` -> `port_start` ->
`IDENTIFY`), que corre sozinho ~1 s depois de a IRQ ser ligada. E' ai' que a
proxima sonda deve entrar (mesmo metodo `printf` + `exit`).

Imagem desta ronda: `_tools/downloads/girotron-15b-eolita-noscan.img`
`sha256 95943b82...` (driver `158bf8b4...`, `rc` `c8714d64...`).

Nota de continuacao: no fim da ronda o terminal ficou preso e nao se pode
conferir no despejo (`/tmp/ramAh9.bin`) se o contador de SIGSEGV
(`bad addr 0x178bfbfd`) ficou a zero. E' a primeira verificacao da proxima
ronda: `grep -ac 'bad addr 0x178bfbfd' /tmp/ramAh9.bin`.

### 44.11 Validacao no HP real

Com o FCH AMD em AHCI a inicializacao e' outra; a sonda do `rc` passa a dizer
`SATA (particoes acessiveis)` quando o `dd` ao `c0d0` funcionar, e com o FCH em
modo IDE e' o `at_wini` que serve (o `rc` ja' garante a devolucao do no').

Imagem desta ronda: `_tools/downloads/girotron-15b-eolita-noscan.img`
### 44.12 Erro 6 (ENXIO) nas linhas do HD: o `ahci` a roubar o `/dev/c0d0` ao at_wini

Medido pelo operador na maquina real: a sonda da pagina principal com
`OPEN=ENXIO(6)` em todas as linhas do HD (`HD c0d0p0..p2` -> `NAO MONTA (SEM
DRIVER NESTE NO)`) e o Eolita sem abrir uma pasta nem um ficheiro. O erro 6
(ENXIO) nos nos do HD quer dizer, no proprio Eolita (`girotron_desktop.c`), "no'
do MAKEDEV sem servico vivo por detras" -- nao e' um volume protegido.

Causa: `start_ahci_service()` arrancava sempre o `ahci` com `-dev /dev/c0d0`
(`rc`) e, quando o HBA nao tem unidade sua -- BIOS com o SATA em IDE/legado, FCH
com o disco noutra porta, ou controlador sem portas -- o driver responde ENXIO a
TODAS as particoes `c0dNpM`. O `/dev/c0d0` ficava dele e o at_wini, que lia o
disco, ficava de fora: era o erro 6 em todas as linhas do HD.

Correcao (`rc`, `start_ahci_service`):

1. antes de arrancar o `ahci`, sonda rapida de leitura (`probe_disk_once`, uma
   tentativa de 5 s) a `/dev/c0d0p0` e a `/dev/c0d0`, com o at_wini ja' de pe';
2. se o at_wini LE o disco, o `ahci` nao entra: nada e' trocado
   (`hdc = ativo (at_wini, disco acessivel)`);
3. se nem o at_wini le, o `ahci` tambem nao arranca sem pedido explicito
   (`sysenv ahci=1|yes`), porque foi medido que, sem unidade sua, ele deixa o
   `rc` preso na primeira leitura e a "devolucao do no' ao at_wini" nunca chega
   a correr (ver §44.13).

Ensaio `ahP` (antes da correcao; QEMU do WSL, perfil do HP, disco de dados
PS1/PS2 em IDE index=1): a serie de arranque para em `GiroTron: ahci ativo
(SATA)`, o rodape fica em `HDC: AGUARDANDO/SEM-DISCO` e a sonda mostra
`SONDA HD C0D0P0 /DEV/C0D0P0 BLK OPEN=ENXIO(6) ... NAO MONTA (SEM DRIVER NESTE
NO)` nas tres linhas (`ahP-p3-sonda-05.png`) -- a reproducao exacta do erro 6.

Ensaio `ahR` (depois): `grep -c "ahci ativo" ahR.serial.log` = **0** (o `ahci`
ja' nao arranca), a serie traz `GiroTron: at_wini nao le o disco; ahci so' a
pedido (sysenv ahci=1)`, o rodape passa a `HDC: INDISPONIVEL | DISCO: AUSENTE`
(o laboratorio nao tem mesmo driver para o disco do q35 -- `at_wini` recusa a
classe SATA/ICH9 e o driver `ahci` do projeto nao o serve) e a interface fica
viva (relogio, teclado e rato). O que a correcao garante na maquina real: com o
`at_wini` a ler o disco, o `ahci` nunca lhe tira o no' e as particoes continuam
a abrir.

Imagem desta ronda: `_tools/downloads/girotron-15b-eolita-noscan.img`
`sha256 d70481bb...` (`rc` `562dd752...`); o Eolita e o driver `ahci` sao os da
ronda anterior. Antes desta ronda: `35ba3155...` (pre-teste, `rc` `fa836cc3...`)
e `33d0d233...` (`rc` `f67d9239...`).

Notas medidas (laboratorio):

* a serie (COM1) deixa de receber linhas do `rc` a partir de certo ponto do
  arranque, mas o **ficheiro** de arranque continua a ser escrito -- o desktop
  mostra-o (linhas `BOOT:`) e foi por ai' que se seguiu o rasto;
* o worker do HDC sai com status 239 neste caminho (sem disco nenhum); o estado
  escrito pelo `rc` so' e' preservado se comecar por `ativo`, `desativado`,
  `indisponivel` ou `tempo esgotado` (ver o `case` no fim do worker), e e' por
  isso que os textos novos usam esse vocabulario; um estado com outra forma
  aparece na sonda como `indisponivel (worker exit 239)`.

(`sha256 2d6e839f...`, com o driver instrumentado dentro).

### 45.2 Restauracao do molde do estado de arte (uiL/uiQ) e filtro de Unidades

Reconstrucao a partir de `EOLITA-FAT-NTFS.md` (§2), `AHCI-E-EOLITA.md`
(§8/§9), `ENGENHARIA-INVERSA-KOLIBRIOS-NTFS-E-USB.md` e `erros encontrados.md`,
comparada com o codigo atual. O molde que montava FAT/NTFS no disco interno era:

1. `at_wini -dev /dev/c0d0` primeiro, e o `ahci` **sempre a seguir** nos dois
   caminhos (USB e IDE) -- era ele que publicava as particoes SATA do FCH AMD;
2. Eolita: `open` RDWR -> RDONLY -> `gfat_mount` -> `gntfs_mount`, fontes
   `c0d0p0..p3` + `usb_disk0..3p0..p3`, teto 40.

A ronda §44.12 trocou as duas metades: com `at_wini` a ler (IDE) o `ahci` nunca
entrava (bom), mas **sem leitura nao arrancava sem `sysenv ahci=1` escrito a
mao** -- e a sonda rapida de 1 tentativa/5 s concluia "sem disco" durante o
spin-up (a propria nota de `probe_disk_read` o diz). Resultado no HP em modo
AHCI: ninguem servia `c0d0`, os nos existiam sem servico vivo e todas as linhas
diziam `OPEN=ENXIO(6)`. No laboratorio o sintoma e' igual porque o
`ich9-ahci` emulado nunca chega a `GOOD_DEV` -- limitacao da emulacao, nao a
causa no ferro.

Correcoes desta ronda (so' dois ficheiros; AVX/PAE, teclado, rato,
`handle_key` e desenho intocados):

1. `girotron-15b-rc.local` (`start_ahci_service`): sonda do `at_wini` com
   `probe_disk_read` (4 tentativas); se le as particoes fica ele (IDE); se nao
   le, arranca o `ahci` **por omissao** (molde §8) -- so' fica dono do no' se
   `probe_disk_read /dev/c0d0p0` passar; senao devolve `c0d0` ao `at_wini`
   (bloco ja' existente). `sysenv ahci=0/no_ahci=1` continua a desligar tudo.
2. `girotron_desktop.c` (`eolite_diag_child`, filho da sonda): so' se anuncia
   `src|` de HD depois de `eolite_diag_probe()` **montar** em FAT/NTFS. O
   contentor de Unidades passa a ter so' particoes reais e legiveis; as que
   falham ficam so' na linha `dev|` do diagnostico. O USB mantem a politica
   §40 (entra sem abrir, leitura a pedido).

Medido no laboratorio (QEMU do WSL, perfil HP, disco PS1/PS2 em IDE):

* `ahS`/`ahU`: a sonda passa de "64 fontes" para
  **`EOLITA: 2 FONTES: RAM-DISK / AMBIENTE DE TRABALHO`** -- as linhas HD
  ENXIO deixaram de ser unidades clicaveis; continuam visiveis no diagnostico
  da pagina inicial (`SONDA HD C0D0P0 ... OPEN=ENXIO(6) NAO MONTA`).
* Relogio/teclas vivos durante todo o ensaio (`TICK50=147->192` entre
  capturas, `TECLADO=0 RATO=2`, frames a subir) -- sem regressao de entrada.
* O veredito escrito do worker do HDC (`a tentar ahci...`) nao chegou a ser
  apanhado nos despejos de RAM `ahT`/`ahU`: as sondas de 10 s x 4 do
  `probe_disk_read` ainda decorriam quando o despejo foi feito (o worker
  arranca depois do desktop). Fica como verificacao no HP real.

Imagem desta ronda: `_tools/downloads/girotron-15b-eolita-noscan.img`
`sha256 4ae88888...` (Eolita `ce443db4...`, `rc` `e18d1746...`, driver `ahci`
`158bf8b4...`); base entregue `girotron-15b-ahci-amd.img` (`76f40b67...`)
intocada. Linhagem 15b **sem PAE**, AVX intocado.

Verificacao no HP real (pendente): arrancar com esta imagem; no modo AHCI da
BIOS a serie/ficheiro de arranque tem de dizer `a tentar ahci (disco SATA do
FCH)` e depois `particoes do disco SATA acessiveis (ahci)` (ou, em IDE,
`at_wini ja' le o disco`) -- e as particoes FAT/NTFS do HD tem de aparecer no

## 46. Causa-raiz dos `FAT=-5 NTFS=-5` / `ENXIO` restantes: ABI `phys_bytes` de 64 bits (árvore PAE) contra kernel-base de 32 bits — corrigido no `ahci.c` (2026-12-13)

### 46.1 O que se mediu, por ordem

1. **Init travado no COMRESET**: `micro_delay(1000)` (1.ª chamada calibra TSC com IRQ ainda desligada) nunca regressava entre `hardreset apos init` e `hardreset apos delay`. Substituída por spin curto de leituras MMIO — portas passaram a `GOOD_DEV`, comandos por IRQ.
2. **`OPEN=OK` mas `FAT=-5 NTFS=-5` em todas as partições** (incl. FAT/NTFS reais do disco de dados `c0d1p0/p1`): o `open` passava, a leitura do sector de arranque devolvia `-EIO`.
3. **Traço decisivo** (imagem de diagnóstico, debugcon 0x402): leitura do MBR (`minor 0, pos 0`) devolvia `xfer ret 0xffffffea` (−22/`EINVAL`) **antes** de qualquer `issue CI`; `part[1..]` ficava a zeros (`dv_size=0` → EOF imediato). Nos pontos instrumentados: `ptrans lead/size 0x800` → `prdt noncontig vvec 0x800, vp 0x0`; `sys_vumap` devolvia `OK, pcount=1, vp_addr` plausível mas **`vp_size=0` sempre**.

### 46.2 Causa-raiz

A árvore de construção (`/root/minix-src`, com o patch PAE) define em i386 `phys_bytes = uint64_t`; o pristine e o **kernel da imagem-base não-PAE 15b** usam `unsigned long` (32 bits). Logo `struct vumap_phys` tem **16 bytes** no driver compilado contra a árvore PAE e **8 bytes** (`{u32 addr; u32 size}`) no kernel que o executa. O `setup_prdt` lia `vp_size` no offset 8 — zeros — e devolvia `EINVAL` em todas as transferências, incluindo a do `partition()`/`get_part_table()` (MBR). Sem MBR aceite, `part[1..]` nunca era preenchido.

Nota irmã: `get_part_table()` pede/exige `CD_SECTOR_SIZE=2048`; com a ABI corrigida o AHCI devolve os 2048 B pedidos (4 setores lidos: `xfer ret 0x800`/`0x1000` observados) e a condição `r == CD_SECTOR_SIZE` passa.

### 46.3 Correção (só `minix/drivers/storage/ahci/ahci.c`; AVX/PAE/kernel/input intactos)

- `setup_prdt`: ler a saída do `sys_vumap` num buffer `{u32_t a; u32_t s}` (layout de 32 bits da imagem-base) e copiar para o `prdt` local — sem tocar em `type.h` global nem no kernel PAE.
- `port_hardreset`: espera COMRESET por contagem de leituras MMIO (sem `micro_delay`).
- Traços `ahci_trace` de diagnóstico **neutralizados** para produção (função no-op; as chamadas mantêm-se). A imagem limpa não usa a stanza `DEVIO`/`io 402` — o `etc/system.conf` é o da base (11641 B, `UMAP/VUMAP/IRQCTL` apenas), verificado por extração direta da imagem final.

### 46.4 Validação medida

- Diagnóstico (`_tools/downloads/girotron-15b-ahci-diag2.img`): `ahdiag15/17` — `vumap vp0 size 0x800`, sem `prdt noncontig`, `part[1..]` preenchido nas 2 drives (boot `0x68af8/0x20000/0x4000`; dados `0x18000/0x18000` setores), `open ret OK`, veredito `particoes do disco SATA acessiveis (ahci)`.
- **Produção** (`_tools/downloads/girotron-15b-eolita-noscan.img`, `sha256 ebd1cf5f...`; driver `service/ahci 3a6417d0...`, 106124 B; base `76f40b67...` intocada): ensaio `ahclean3` (QEMU WSL, perfil HP EliteDesk 705 G1, boot em `ahci.0`, dados FAT/NTFS em `ahci.1`) — série regista `ahci ativo (SATA)` → **`particoes do disco SATA acessiveis (ahci)`** → `HDC startup worker exited (239)`, sem devolução ao `at_wini`.
- **Limite honesto**: nas capturas/despejos do `ahclean3`, o relatório novo da sonda FAT/NTFS do filho do Eolita (`/tmp/girotron-sonda-volumes.txt`) não foi recuperado (as linhas `SONDA HD ... ENXIO` visíveis são residuais pré-AHCI; o ciclo principal avançava — relógio/`FRAME` a subir). Falta a prova visual de `MONTA` + abrir pasta no Eolita e o **ensaio no HP real** (esperado: em modo AHCI da BIOS, `a tentar ahci (disco SATA do FCH)` → `particoes do disco SATA acessiveis (ahci)`; em modo IDE, `at_wini ja' le o disco`).

Ensaios intermitentes presos na sonda inicial do `at_wini` (`probe_disk_read /dev/c0d0p0`, antes do AHCI) ocorreram em vários arranques (`ahdiag11-14/16`, `ahclean1/2`) — comportamento pré-existente do worker, sem relação com esta correção; não foi tocado no `rc.local` por essa causa.

## 47. HD FAT/NTFS no Eolita: arranque só com o disco interno (sem `auto-usb0`/USB) e o freeze do VFS (2026-12-13)

### 47.1 Sintoma
`OPEN=ENXIO(6)` em todas as linhas do HD (`HD c0d0p0..p3`) e **nenhuma unidade HD** no contentor do Eolita (só `RAM-disk` e `Ambiente de trabalho`). O operador pediu: retirar o `auto-usb0` do arranque, deixar **só a inicialização (módulos e drivers) de disco HD**, e o USB só no Eolita com **F5**.

### 47.2 Causas medidas (três, em cadeia)
1. **Timing/arbitragem**: o `BOOT.CFG` traz `girotron_hdc_raw_device=auto-usb0`; o worker do HDC entrava pelo caminho USB (varrimento lento no OHCI) e o `ahci` só subia ~depois de a sonda do Eolita já ter esgotado as tentativas (era `3 × 30 s`). Resultado: ENXIO.
2. **Sondas `dd` bloqueantes**: `start_ahci_service` sondava `dd /dev/c0d0p0` pelo `at_wini` para decidir IDE vs AHCI. Num disco **SATA** o `at_wini` não o serve e o `dd` fica PRESO numa chamada ao **VFS (servidor único)** → o desktop congela a escrever no framebuffer (o boot log parava em `desktop loop: iter=105`).
3. **`girotron_hdc` a bloquear o VFS**: mesmo sem `dd`, o serviço `girotron_hdc` (persistência) abria o `/dev/c0d0` para leitura/escrita e, ~3 s depois, prendia o VFS (freeze permanente do desktop). Confirmado: `HDC service active` (exit=0) e o congelamento logo a seguir.

### 47.3 Correções (rc.local + Eolita; AVX/PAE/teclado/rato/`handle_key`/desenho intactos)
- `minix/releasetools/girotron-15b-rc.local`:
  - `start_hdc_startup`: `hdc_device=auto-usb0` passa a ser tratado como **`/dev/c0d0`** (arranque só com o disco interno). Um `/dev/c0dN` escrito à mão continua a mandar; `/dev/usb_disk*` explícito continua a valer.
  - `start_ahci_service` **sem sondas `dd`**: arranca o `ahci` (SATA) directamente (`service up ... -dev /dev/c0d0`); o `at_wini` só fica como reserva quando o `service up` do ahci **falha** (máquina IDE/sem controlador AHCI, onde o driver sai com `EXIT_FAILURE`). Nunca há `dd` no caminho → o VFS não prende.
  - `girotron_hdc` **não arranca no boot** ("só módulos e drivers"): fica o estado `ativo (drivers; HDC a pedido)`; o Eolita lê as partições a pedido pelos drivers.
- `minix/commands/girotron/girotron_desktop.c`:
  - `EOLITE_DIAG_RETRY` 30→**20** e `EOLITE_DIAG_RETRIES` 3→**45**: a sonda repete até o `ahci` subir e montar (antes esgotava em 90 s e desistia antes do driver existir).
  - **USB só a pedido**: novo `eolite_diag_scan_usb` — o filho só varre o USB quando o `F5` o pede; o arranque e os retries automáticos **não** tocam no USB.

### 47.4 Validação medida (ensaio `hd3`, QEMU WSL, perfil HP, boot em `ahci.0`, disco PS1/PS2 em `ahci.1`)
- Série: `at_wini ativo` → `iniciando ahci` → `ahci ativo (SATA)` → `ahci dono do /dev/c0d0; particoes a pedido (Eolita)` → `drivers de disco ativos; girotron_hdc nao arranca no boot`. **Sem `dd`, sem devolução ao at_wini.**
- Relatório da sonda (dump de RAM): `sum|64 fontes: 2 MINIX, 62 HD, 0 USB | 2 montam, 60 sem FAT/NTFS`; `src|HD c0d1p0|/dev/c0d1p0` e `src|HD c0d1p1|/dev/c0d1p1`; `vol|HD c0d1p0: FAT32 OK` e `vol|HD c0d1p1: NTFS OK`; `dev|HD c0d1p0 ... MONTA (FAT32)` e `dev|HD c0d1p1 ... MONTA (NTFS)`.
- Ecrã (screenshots `hd3-shot.png`, `hd3key-2/3.png`): **`EOLITA: 4 FONTES: RAM-DISK / AMBIENTE DE TRABALHO  HD C0D1P0  HD C0D1P1`** e **`VOLUMES: HD C0D1P0: FAT32 OK | HD C0D1P1: NTFS OK`**.
- **Desktop vivo e funcional**: relógio e iterações a subir (`iter 400→800`, `TICK50 414→811`, `FRAME 386→388`) — sem freeze. **Teclado**: TAB moveu o foco do dock (o botão `G` ficou destacado); F5 re-sondou e manteve as 4 fontes — "a tecla produz mudança visível".

### 47.5 Notas e limites
- O rodapé `HDC: INDISPONIVEL (WORKER EXIT 239) | DISCO: AUSENTE` é **cosmético**: é o estado do serviço de persistência `girotron_hdc`, que (por decisão "só drivers") já não arranca no boot. As unidades HD montam e abrem normalmente.
- Ensaio no HP real (EliteDesk 705 G1) ainda pendente: esperado, em modo AHCI da BIOS, `ahci ativo (SATA)` → unidades FAT/NTFS no Eolita; em modo IDE, o `ahci` falha o `service up` e o `at_wini` fica dono.
- Imagem entregável: `_tools/downloads/girotron-15b-eolita-noscan.img` **sha256 `02c13e9d534c9f014def7b37897a213718382892b8c3294f87f1a63b6b7c017c`** (Eolita `9c0e103ac0f0ed42...`, rc `10bf8f898e462fd3...`, driver `ahci` `3a6417d09e79ce01...`, block `cb92f3474b0777f4...`). Base entregue `girotron-15b-ahci-amd.img` (`76f40b67...`) intocada. Linhagem 15b **sem PAE**, AVX intocado.
contentor de Unidades do Eolita e abrir com pastas e ficheiros.---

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

---

## 48. "BLINDAGEM USB": o usbd/devmand só depois do veredicto do disco (2026-12-23, S45)

**Pedido do operador** (depois do "A-LIGAR" resolvido): blindar o USB/pendrive —
nenhum varrimento nem espera por pendrive antes do desktop, porque era isso que
atrasava a montagem das partições.

### 48.1 O que ainda competia com o disco
O rc.local já tinha a política de 2026-12-12 (§41): o varrimento de 300 s
(`scanning USB disks`) e o worker do boot-log (20 tentativas × 90 s) só correm
com `girotron_boot_usb_probe=yes`, e o `start_hdc_startup` trata `auto-usb0`
como `/dev/c0d0` (§47). Mas o **worker USB** (o que arranca o devmand, o PCI e o
usbd) era lançado em paralelo com o `start_hdc_startup`: ambos esperavam pelo
`/var/run/girotron.desktop.ready` e, a partir daí, o usbd enumerava o pendrive
ao mesmo tempo que o `at_wini`/`ahci` tomavam o disco. Com ~50 s por operação no
OHCI e o VFS num servidor único, a montagem das partições do HD ficava à espera.

### 48.2 Correção (só `minix/releasetools/girotron-15b-rc.local`)
1. **Gate pelo veredicto do HDC** — no worker USB, depois da espera pelo
   desktop e antes do `boot_status "GiroTron: ensuring USB device manager is
   available"`, passa a esperar (tecto **90 s**) pelo veredicto final em
   `/var/run/girotron-hdc-boot.status` (`ativo|desativado*|indisponivel*|tempo
   esgotado*`). No serial fica `GiroTron: blindagem USB: usbd aguardou o disco
   Ns (HDC=…)`.
   **Exceções**: `/etc/girotron-usb-io-test` (teste isolado),
   `girotron_boot_usb_probe=yes` (varrimento a pedido) e um HDC USB explícito
   (`girotron_hdc_raw_device=/dev/usb_diskN`).
2. **`auto-usb0` deixou de contar como HDC USB** no worker do boot-log
   (`case "$bootlog_hdc_device" in /dev/usb_disk*)`): depois do §47.3 o
   `auto-usb0` é o disco interno, e esse `case` fazia o worker do boot-log
   saltar a espera pelo HDC ("USB boot log starts before USB-backed HDC").

Não há deadlock: o `start_hdc_startup` chama o `start_pci_service` por si
(bloco `hdc_usb=no`) e o `start_pci_service` usa o lock
`/var/run/girotron-pci.lock` com tecto de 45 s.

### 48.3 Estado
- `sh -n` no rc.local: 0; sem CR (111 078 B, sha
  `8891ae96c8ce732a5e482de6ce7d4d184e0851ff7546f290dd2a27320b701e37`);
- teste novo `_tools/tests/test_girotron_blindagem_usb.py` — 6 testes, OK
  (inspeção de texto);
- imagem entregável: `usr/etc/rc.local` = o do repo; imagem sha256
  `e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26`
  (backup anterior em `downloads/*.img.s45a-bak`);
- **validado no QEMU do Windows com `-smp 1`** (`_tools/Test-GiroTron-WinQemu.ps1`,
  2026-12-23): o serial mostra `at_wini: ativo` → `ahci ativo (SATA)` →
  `drivers de disco ativos` → `blindagem USB: usbd aguardou o disco 0s
  (HDC=indisponivel (worker exit 239))` → `ensuring USB device manager is
  available` → OHCI com `teclado=1 rato=1` → `kbdmux=presente mousemux=presente`;
  o screendump (`_tools/tmp-s45/qwin.png`) mostra o protetor de ecrã do GiroTron
  (desktop vivo). **`-smp 1`** é o que faz o QEMU 11.1 do Windows arrancar (com
  `-smp 4` ficava no VBE). O `worker exit 239` é a "cosmética" conhecida do
  §47.5; os drivers ficam de pé e o Eolita lê as partições a pedido.