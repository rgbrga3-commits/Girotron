# marcos.md — registo de marcos do GiroTron MINIX

Cada linha e um marco com **data e hora**, a **imagem** usada e o **resultado**
medido (deu certo / nao deu). O detalhe tecnico esta em
`CONTINUAR-PROJETO.md`; aqui fica o historico curto, para nunca se perder o que
ja foi tentado.

Nota histórica: **até 2026-11-27 nenhuma imagem conseguiu criar ou gravar um
disco USB no computador real** (HP EliteDesk 705 G1). R46 ainda não foi
validada com sucesso em hardware físico: v4 e v6 reiniciaram no HP antes de a
interface aparecer. A direção atual volta à v4, mantém SMP e os testes
AVX/SYS_AI ativos, e investiga os campos lineares VBE/framebuffer; a derivada
v4-fix-v1 mostrou a interface no QEMU, mas aguarda teste físico.

## Estado atual — R46 e candidata SMP uiW (2026-12-05)

R46 permanece como referência canônica. A candidata atual v4 preserva o
`BOOT.CFG`/helper da uiW, usa `vesa on`, adia `input`/`pckbd` até depois do
primeiro frame e não desenha linhas de log no framebuffer. No QEMU Haswell/4
CPUs/xHCI, uma tentativa de enviar tecla e mouse antes do primeiro frame foi
feita; o guest chegou à interface 1280x800 após 68 s, mas a entrega desses
eventos ao guest não foi confirmada. Essa execução R46 não aprovou SMP; o
status AVX externo continua 240. PAE e acesso acima de 4 GiB continuam
desativados; Eolita FAT/NTFS, AHCI e input/USB em hardware não foram validados
na R46. Separadamente, a candidata final uiW para SMP passou o boot visível
com quatro CPUs no QEMU em 2026-12-05; ela não substitui R46 como base geral e
não aprova PAE nem AVX. Detalhes, hashes e evidências:
[limites.md](./limites.md).

### Candidata SMP final uiW — PASS no QEMU com quatro CPUs (2026-12-05)

| Imagem | SHA-256 | Resultado |
|---|---|---|
| `girotron-15b-uiW-smp-final-4cpu.img` (185597952 bytes) | `9770e0b8816e310319fa3039c93a1524e164a2503539d7d17c9ad457a76f8bf3` | QEMU visível, `-smp 4`, Opteron_G5/TCG, xHCI; desktop 1280×800 reconhecido em 74 s; sem STOP/reset; total 96 s. PASS apenas para SMP/desktop QEMU, não hardware. |

A captura, serial, configuração de execução e manifesto estão em
[`limites.md`](./limites.md). O `BOOT.CFG` veio da imagem v13 solicitada
(2044 bytes, SHA-256
`4a7b7e0e233b89ea05730649800b8a8a9abf758b6273b40e0f84371a564d0b2f`).
Somente `KERNEL` mudou em relação à base de build; os módulos de UIW foram
preservados conforme manifesto. Uma tentativa anterior encerrada aos 65 s foi
curta demais: a mesma linhagem atingiu o primeiro frame aos 69 s e a execução
final aos 74 s. Esse FAIL por limite de tempo não demonstra falha SMP. PAE e
AVX permanecem fora desta imagem/resultado.

O stack de patches SMP aplicado está listado em
[`apply-girotron-minix-patches.sh`](./minix/patches/apply-girotron-minix-patches.sh)
e em [`limites.md`](./limites.md). Imagens antigas que não chegaram ao desktop
permanecem resultados históricos independentes; não misturar seus módulos
com esta imagem final.

### Diagnóstico do congelamento — candidata preparada, HP pendente (2026-12-05)

| Imagem | SHA-256 | Resultado |
|---|---|---|
| `girotron-15b-uiW-smp-freeze-diagnostic-eof-recovery-4cpu.img` (185597952 bytes) | `6645ba8a7aff378fd6d07d0faf236c2876dd4f72e1d67aa5da2235f5480e18a5` | QEMU visível, 4 CPUs; primeiro frame aos 76 s; QEMU permaneceu ativo até 138 s sem STOP/reset. Após 62 s, a captura mostra `tick50=4`, `frame=5`, sem eventos de teclado/rato e estados críticos no painel: ciclo sem avanço observável. Primeiro frame PASS; congelamento reproduzido no desktop QEMU, causa não isolada. HP/foto pendentes. |

O manifesto confirma somente `MOD06_MEMORY` alterado em relação à imagem SMP
final e `BOOT.CFG` igual à origem v13. `PAE` e `AVX` estão desligados. Além do
contador independente `tick50`, a candidata fecha descritores de teclado/rato
se `read()` retornar EOF; o QEMU não confirmou que esse ramo foi acionado.
Captura, serial, resultado e comando estão em [`limites.md`](./limites.md).

Iterações diagnósticas anteriores (painel sem heartbeat e heartbeat sem EOF)
foram preservadas como evidência, mas estão supersedidas pela imagem da tabela.
Nenhum teste ou fotografia no HP foi feito nesta sessão.

Correção do relato físico registrada em 2026-12-04: a tela já está escura e
congelada antes do primeiro frame; a interface nunca aparece. O usuário não
atribuiu à tecla a causa da pane ou de eventual reinício.

O `BOOT.CFG` original de uiW e da v4 base tinha hash
`3c5342c0fc15f64c8d0f126935dca733cb089fe5d5e1fd80558769bf01c7c77f`. As v3
e v4 preservam o menu/helper, alterando o comando da entrada padrão para
`vesa on`; ambas têm `BOOT.CFG` SHA-256
`4a7b7e0e233b89ea05730649800b8a8a9abf758b6273b40e0f84371a564d0b2f`.
Os testes automáticos continuam iniciando após o primeiro frame. Hardware
físico continua pendente.

| Imagem | SHA-256 | Resultado |
|---|---|---|
| `girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4.img` (185597952 bytes) | `a2c82a56df40bba0ac64a69437d56610823986c954bbce9918ba30ce78d75803` | Tentativa de envio de tecla/mouse antes do primeiro frame (entrega ao guest não confirmada); desktop 1280x800 após 68 s; input só inicia após frame; sem registro de panic/reset; SYS_AI sem PASS; AVX externo 240; HP pendente. |
| `girotron-15b-v13-vbe-edid-auto-smp4-avx-sysai-v3.img` (185597952 bytes) | `19cace7a8f8214ed53d9c17e310aa947b2dca814eba2ff3f599cdb2b45a3c6483` | `vesa on`: EDID 1280x800; desktop após 73 s; SYS_AI PASS em CPUs 1–3; AVX externo 240. |
| `girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.img` (185597952 bytes) | `c041f8c3bec7dd1361c2b53574f023e987e87878b2a4aa64febfae2af8dbab06` | Modo explícito 1024x768; desktop visível após 84 s; SYS_AI não chegou a PASS nessa execução; AVX externo 240. |
| `girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1.img` (185597952 bytes) | `c90385857e87c932abda9fffedda0ad15ff31e67d667d69809102627939e5346` | Duas execuções QEMU: desktop visível 1024x768; primeiro frame antes dos testes; SMP4/SYS_AI PASS; AVX externo 240 (pendente). Manifesto em [limites.md](./limites.md) |

O v2 integra seleção VBE automática de 32/16 bpp por EDID, fallback seguro
640x480, profundidade padrão 32 bpp e remoção da espera bloqueante de cinco
segundos em erro de modo. O v3 validou `vesa on` no QEMU; a v4 acrescenta
inicialização de input após o primeiro frame e remove os painéis de log da
tela. Validação física do VBE/SMM/teclado continua pendente.

| Imagem | SHA-256 | Resultado |
|---|---|---|
| `girotron-15b-v13-sysai-window-smp4-avx-r46-final-test-order.img` (185597952 bytes) | `1222012cbbf2554ba9bdb11517e4f97b43f4e4208ffdbfa9f3bcaaf10da53332` | Base R46: QEMU desktop visível e `SYS_AI_KERNEL_TEST: PASS`; AVX externo 240; sem validação física |
| `girotron-15b-v13-r46-vbe-framebuffer-v4-fix-v2.img` (185597952 bytes) | `b30b324d6976c63073a1697948754c6e832b7572c4d58633bb850e4adfa6f822` | Derivada da v4 com boot monitor VBE atualizado; SMP/AVX/SYS_AI ativos; QEMU: interface visível e SYS_AI PASS; AVX externo 240; aguarda teste no HP |

---

## 1. Imagens geradas e impressoes digitais

| Imagem (tag) | SHA-256 (inicio) | Boot ID | Uso |
|---|---|---|---|
| `...-r46-final-test-order` | `1222012c…da53332` | — | **base atual**; verificação QEMU descrita acima |
| `...-20261124d-mouseOK-ntfs-fatOK` | — | — | referencia do utilizador (mouse + NTFS/FAT OK) |
| `...-20261125l` | `9e2bb64c…b193df` | — | diagnostico tty/worker |
| `...-20261125m` | `84a55178…0622568` | — | batimento do worker |
| `...-20261125n` | `9c113276…d5483a` | — | `event worker started` |
| `...-20261125o` | `17874441…0084dc` | — | espera sincrona no anel |
| `...-20261125p` | `b1d2ea4f…524f71` | — | `down_timed` -> `down` |
| `...-20261125q` | `3bc06fca…ee0f69` | — | CTRL+ALT+DEL |
| `...-20261125r` | `f58dc2cc…600d47` | — | HID nao arranca |
| `...-20261125s` | `d10a7c88…c41afb4` | — | nao usar |
| `...-20261125t` | `f13f19de…beeceec18` | — | nao usar |
| `...-20261125u` | `4307141f…696d36bf` | — | nao usar |
| `...-20261125v` | `ba81c335…255e526f` | `20261126-a4bccd33` | contadores em ficheiro |
| `...-20261125w` | `593ddb9f…ef654abe` | — | estavel (referencia boa) |
| `...-20261125y` | `29c5a97f…e727e29` | `20261127-a4bccd33` | `down_timed` (regrediu) |
| `...-20261125z` | `27e467d3…524befc4` | — | contadores dispatcher |
| `...-20261127-aa` | — | — | contadores dispatcher (regrediu) |
| `...-20261127-bb` | `a7f63526…d322c36` | `20261127-d9012c16` | `fsync` FAT32 |
| `...-20261127-cc` | `7ea2541c…74c724e` | `20261127-da8118b0` | FAT32 de referencia |
| `...-20261127-dd` | `7be8b6c4…a6e693dc` | `20261127-da8118b0` | rasto ficheiro-primeiro |
| `...-20261127-ee` | `9e23d1e7…cb7d80ae` | `20261127-3860fa01` | colar no editor + contadores |
| `...-20261127-ff` | `79c2cac9…63604438` | `20261127-87b92d2a` | tty nao bloqueante |
| `...-20261127-gg` | `36f50ff8…9ed73fcba` | `20261127-f68b9e14` | sem `printf` no rasto |
| `...-20261127-hh` | `e2c2bc0a…2ea9e6ba` | `20261127-f68b9e14` | `yield` na espera |
| `...-20261127-ii` | `5eb3b732…6c9771ac75` | `20261127-f68b9e14` | espera limitada do agendador |
| `...-20261127-jj` | `bcbe83f2…44d3f34440` | `20261127-f68b9e14` | 2.o xHCI encontrado |
| `...-20261127-kk` | `8ab5266d…63cbbbc1a3` | `20261127-50d3c278` | limite de desenho (rato) |
| `...-20261127-ll` | `b916435f…b81bb4f4` | `20261127-0619f258` | reset de porta no treino do link + rato opcional (interface nunca falta) |
| `...-20261128-mm7` | `827e8968...31d43f56` | `20261128-0619f258` | **EHCI com transferencias** (qTD/qHD, controlo + bulk) e escolha do controlador que ve dispositivos |
| `...-20261128-mm9` | `e96567b5...3bdc544a` | `20261128-0619f258` | EHCI tambem com **interrupcao** (HID) + OHCI com ED/TD (experimental) |
| `...-20261128-mm10` | `cb296323...39866135f` | `20261128-0619f258` | OHCI: conclusao tambem pelo WDH (ainda sem enumerar) |
| `...-20261128-mm11` | `a28c32e7...bf5d8e608` | `20261128-0619f258` | xHCI: `ISP` + `TD Size` no data stage (descritor curto de dispositivo low/full-speed) |
| `...-20261128-mm12` | `abf1cbfb...8cdff09de` | `20261128-0619f258` | **OHCI: TailP e o sentinela do fim da cadeia** (o TD de estado passa a ser processado) |

---

## 2. Marcos no computador real (HP EliteDesk 705 G1)

| Data/hora | Imagem | O que se tentou | Resultado |
|---|---|---|---|
| 2026-11-24 | `...-20261124d` | referencia do utilizador | **Rato e NTFS/FAT OK** (unico marco bom conhecido) |
| 2026-11-25/26 | `l`…`v` | diagnostico do `usbd` no arranque | **NAO DEU**: o `usbd` parava em `after usbd_init` / `before HCD initialization` |
| 2026-11-27 **19:03** | `ee` | rasto do `usbd` com ficheiro-primeiro | **NAO DEU**: `usbd` preso **dentro do proprio rasto** (escrita bloqueante em `/dev/tty00`) |
| 2026-11-27 **21:05** | `ii` | `O_NONBLOCK` + `yield` | **PARCIAL**: `usbd` arranca e nao congela (`worker alive loops 2000`, `dispatcher rx=1439`), mas `xHCI[0]` com 4 portas `ccs=0` e a procura do 2.o xHCI a falhar |
| 2026-11-27 **21:41** | `jj` | procurar os **dois** xHCI | **PARCIAL**: aparece `candidate 1 is 0.16.1`, mas `xHCI[1]` tambem sem dispositivos |
| 2026-11-27 **22:25** | `kk` | limite de desenho + reset | **NAO DEU**, mas **revelou a causa**: `xHCI[1] port 4 PORTSC=0x2e1 ccs=1 pls=7 speed=0` -> `root port 4 connected at unsupported speed ID 0` |

### Diagnostico fechado no HP (2026-11-27 22:25)

* `xHCI[1]` (`0.16.1`), **porta 4**, tem um dispositivo ligado (`ccs=1`);
* a porta esta em **`pls=7` (Polling)** com **`speed=0`** — o treino do link
  ainda nao acabou;
* o driver lia a velocidade nesse instante e rejeitava: **`unsupported speed ID
  0`** -> o dispositivo nunca era enumerado;
* consequencia: **nenhum disco USB, nenhuma gravacao e rato sem eventos**
  (`eventos=0` na sonda da imagem `kk`).

---

## 3. O que DEU CERTO (verificado)

| Data/hora | O que | Onde | Evidencia |
|---|---|---|---|
| 2026-11-26 | enumeracao completa (GET_DESCRIPTOR -> SET_ADDRESS -> config) | QEMU (`p`) | `HCD: enumeration complete` |
| 2026-11-27 | `usbd` deixa de congelar no HP | PC real (`ii`) | `worker alive loops 2000`, `dispatcher rx=1439` |
| 2026-11-27 | sonda deixa de mentir no PCI | PC real (`ii`) | `-> PCI: OK (0 = sucesso em MINIX)` |
| 2026-11-27 | vem os **dois** controladores xHCI | PC real (`jj`) | `candidate 1 is 0.16.1 class 0c0330` |
| 2026-11-27 | caminho do disco USB ponta a ponta (1 dispositivo) | QEMU (`hh`,`jj`,`kk`) | `submits=1 ok=1`, `test unit ready`, `submit bulk` cod. 1, `service up ok`, `New USB disk at /dev/usb_disk2` |
| 2026-11-27 | enumeracao de varios dispositivos (teclado+rato+pendrive) | QEMU (`ii`,`kk`) | `device configured` para `18164` e `1575` |
| 2026-11-28 | **enumeracao completa por EHCI** (descritor, SET_ADDRESS, configuracao) | QEMU (`mm7`) | `EHCI: done actual/token 18/...` -> `HCD: enumeration complete` |
| 2026-11-28 | **disco USB numa porta USB 2.0 (EHCI)** | QEMU (`mm7`) | `New USB disk at /dev/usb_disk2`, `service up ok label=usb_disk2`, CBW/CSW a passar |
| 2026-11-28 | EHCI com **transferencias de interrupcao** (HID) e sem regressao no disco | QEMU (`mm9`) | `usb_controller=ehci`, `New USB disk at /dev/usb_disk2`, `problem_lines=[]` |
| 2026-11-27 | limite de desenho (rato nao congela) | QEMU (`kk`) | `GiroTron Desktop: pronto em 1024x768` + disco criado |
| 2026-11-27 | colar texto no editor da Eolita | QEMU (`ee`) | colar no modo EDIT implementado |

## 4. O que NAO DEU CERTO (verificado)

| Data/hora | O que | Evidencia |
|---|---|---|
| 2026-11-27 19:03 | `usbd` a arrancar no HP | parava em `before HCD initialization` (tty bloqueante) |
| 2026-11-27 21:05 | enumerar qualquer dispositivo no HP | `ccs=0` nas portas do controlador 0 |
| 2026-11-27 22:25 | enumerar o dispositivo da porta 4 | `unsupported speed ID 0` (porta em Polling) |
| 2026-11-27 | ler/gravar disco USB no HP | `/dev/usb_disk*` **AUSENTE** na sonda |
| 2026-11-27 | rato funcional no HP | `eventos=0` (USB HID=0, PS/2=0) |
| 2026-11-27 | `dd` com 3 dispositivos em QEMU | `command timed out after 15s` |
| 2026-11-28 | enumerar pelo **OHCI** (rato/teclado USB full-speed) | **DEU** na `mm12`: `OHCI: ports/devices 3/3`, `HCD: enumeration complete` (3 dispositivos), `usb_storage matched`, `New USB disk at /dev/usb_disk2` (a causa era o `TailP`: tem de ser o sentinela do fim da cadeia, nao o ultimo TD) |
| 2026-11-28 | rato USB no PC real | sem confirmacao (o rato FS/LS fica no OHCI, que ainda nao enumera) |
| 2026-11-28 **09:43** | enumerar o dispositivo da porta 4 do xHCI[1] no HP (`mm10`) | **PARCIAL — grande avancо**: a porta **treinou** (`root port 4 treinou (speed ID 2)`, slot activado) mas o `GET_DESCRIPTOR` falhou: `control transfer completion 3, 16 bytes` -> `Sending URB setup packet, failed` |

---

## 5. Proximo marco a validar

* **Imagem `mm10`** (a mais recente): o disco USB numa porta USB 2.0 continua a
  funcionar por EHCI (validado em QEMU) e o xHCI continua a servir teclado,
  rato e disco (validado em QEMU). No HP, a sonda tem de mostrar
  `USBD: active host controller: ehci (1 device(s))` + `New USB disk at
  /dev/usb_disk2`.
* **Rato**: a sonda de 2026-11-28 09:43 mostrou que o rato/teclado do HP
  **esta na porta 4 do xHCI[1]** e que a porta ja treina (`speed ID 2` =
  *low speed*). A falha era o descritor de 18 bytes: em low/full speed vem em
  tres pacotes de 8 e o xHCI precisa de `ISP` (pacote curto) e de `TD Size`
  correcto. A imagem `mm11` traz essa correcao — testar no HP e ler
  `control transfer completion 1, 18` seguido de `HCD: enumeration complete`.
* **OHCI (continua por fazer)**: o controlador executa os nossos TD (visto no
  QEMU), mas o *done queue* (HccaDoneHead e o bit WDH) nunca e publicado para o
  driver. Investigar `HcControlStatus.CLF/BLF`, o par HeadP/TailP e a ordem
  "HCCA -> lista" no mesmo frame; alternativa: lista periodica
  (`HccaInterruptTable`) para o HID.
* Continua por fazer: `dd` com tres dispositivos no xHCI (serializacao do HCD),
  o controlador `uhci` e o "precisa teclar para aparecer a interface".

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