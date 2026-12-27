32 bits = 4 gigas de memoria limite.
# Limites e estado atual do GiroTron

Atualizado em 2026-12-06 10:13 -03:00. Este documento contém limites atuais e registros
históricos. A única imagem autorizada como referência para novas modificações é
[`girotron-15b-hid-proof-ohci-interrupt-idle-v1.img`](./_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img),
SHA-256 `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`.
Seu inventário de módulos, BOOT.CFG, patches e proveniência está em
[`inventario-base-hid-proof.md`](./inventario-base-hid-proof.md). As seções
R46/v13 abaixo são históricas e não autorizam partir dessas imagens.

Para o histórico detalhado, consulte [CONTINUAR-PROJETO.md](./CONTINUAR-PROJETO.md)
e [marcos.md](./marcos.md); os resultados antigos continuam vinculados à imagem
e ao teste que os produziram.

## Base canônica — HID-proof OHCI interrupt idle

A imagem acima é a única base de trabalho. Seu manifesto registra somente
`smp`, com OHCI interrupt idle e BOOT.CFG preservado da base anterior. O usuário
confirmou que a imagem funciona; a execução automatizada registrada nesta
sessão não reconheceu os marcadores de boot/desktop e ficou inconclusiva para
prova visual e input USB. Consulte o inventário para hashes e limitações.

## Histórico — SMP de quatro CPUs (imagem diferente; não é base)

A candidata final específica de SMP é
[`girotron-15b-uiW-smp-final-4cpu.img`](./_tools/downloads/girotron-15b-uiW-smp-final-4cpu.img),
185.597.952 bytes, SHA-256
`9770e0b8816e310319fa3039c93a1524e164a2503539d7d17c9ad457a76f8bf3`.
O manifesto correspondente é
[`girotron-15b-uiW-smp-final-4cpu.img.modules.json`](./_tools/downloads/girotron-15b-uiW-smp-final-4cpu.img.modules.json).
É uma cópia byte a byte da candidata SMP instrumentada que passou antes; o hash
foi confirmado após a cópia e novamente antes/depois do teste final.

Teste final visível em QEMU: **PASS**, 4 CPUs (`Opteron_G5`, TCG multithread),
xHCI, VBE 1280×800; o desktop foi reconhecido após 74 s, o processo continuou
ativo até o fim do teste (96 s totais), sem STOP, reset nem saída antecipada.
A captura mostra a interface completa do GiroTron. Evidências:
[`resultado`](./_tools/test-results/girotron-uiW-smp-final-4cpu-150s-visible.results.txt),
[`captura`](./_tools/test-results/girotron-uiW-smp-final-4cpu-150s-visible.png),
[`serial`](./_tools/test-results/girotron-uiW-smp-final-4cpu-150s-visible.serial.log)
e [`comando QEMU`](./_tools/test-results/girotron-uiW-smp-final-4cpu-150s-visible.qemu-command.txt).
Uma coleta QMP da imagem binariamente idêntica registrou `ap_cpus_booted=3`,
estágios de boot `[0,10,10,10]` e estágios de startup `[0,4,4,4]`:
[`diagnóstico QMP`](./_tools/test-results/girotron-uiW-smp-ap-stages-diagnostic-4cpu-150s-visible.serial.log.qmp-diagnostic.txt).
Isso, junto da configuração QEMU `-smp 4`, comprova a inicialização dos três
APs e a apresentação do desktop; não é uma validação no hardware físico.

O manifesto registra somente `KERNEL` alterado em relação à base de build,
todos os demais módulos preservados, e `BOOT.CFG` byte a byte igual à origem
solicitada `girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4.img`
(2044 bytes, SHA-256
`4a7b7e0e233b89ea05730649800b8a8a9abf758b6273b40e0f84371a564d0b2f`).
A base de build registrada é `girotron-15b-uiW-smp-stack-sync-cleanvm-libsys-20261205.img`,
SHA-256 `dcb27a62508951a0951779bd33b6ef74dd13f49b1de6ea79e5624b2af1caacd1`.
O stack que compõe o kernel está registrado em
[`apply-girotron-minix-patches.sh`](./minix/patches/apply-girotron-minix-patches.sh)
e inclui os patches `girotron-smp-max-cpus`, `smp-acpi-init-order`,
`smp-acpi-split-init`, `smp-ap-idt-copy`, `smp-percpu-entry-msr`,
`smp-entry-stack-sync`, `smp-ap-boot-stages`, `smp-enable-apic-default`,
`smp-ap-startup-tsc-timeout`, `smp-ap-startup-poll-bound`,
`smp-ap-startup-no-tsc`, `smp-init-sipi-protocol` e
`smp-target-init-deassert`. Os arquivos-patch individuais permanecem em
[`minix/patches/`](./minix/patches/).

## Candidata diagnóstica do congelamento — SMP/QEMU (2026-12-05)

Imagem preparada para o teste no HP:
[`girotron-15b-uiW-smp-freeze-diagnostic-eof-recovery-4cpu.img`](./_tools/downloads/girotron-15b-uiW-smp-freeze-diagnostic-eof-recovery-4cpu.img),
185.597.952 bytes, SHA-256
`6645ba8a7aff378fd6d07d0faf236c2876dd4f72e1d67aa5da2235f5480e18a5`.
O manifesto
[`girotron-15b-uiW-smp-freeze-diagnostic-eof-recovery-4cpu.img.modules.json`](./_tools/downloads/girotron-15b-uiW-smp-freeze-diagnostic-eof-recovery-4cpu.img.modules.json)
deriva da imagem SMP aprovada (`9770e0b8…`): somente `MOD06_MEMORY` mudou;
`BOOT.CFG` continua byte a byte igual à origem v13 solicitada (2044 bytes,
SHA-256 `4a7b7e0e…`). `PAE=0` e `AVX=0`; esta imagem testa apenas a linha SMP e
o diagnóstico do desktop.

O painel inicial em
[`girotron_desktop.c`](./minix/commands/girotron/girotron_desktop.c) mostra
estados de INPUT/PCKBD, PCI/AT_WINI e USB/HDC, contadores de teclado/rato e as
últimas sete linhas do log de arranque. `tick50` é contado nos timeouts de
50 ms, independentemente de `time()`, e o painel redesenha a cada 20 ticks.
Também foi corrigido o tratamento de `read()==0` em `/dev/kbdmux` e
`/dev/mousemux`: fecha o descritor EOF, regista o evento e mantém o desktop
ativo, em vez de deixar um fd encerrado no `select()`. O teste QEMU não mostrou
uma linha EOF no log visível, portanto essa condição não foi confirmada como
causa do relato físico.

Teste visível final: QEMU `pc`/`Opteron_G5`, quatro CPUs, xHCI, HID USB
conectado. O desktop apareceu aos 76 s; a execução terminou aos 138 s, com
QEMU ainda ativo e sem STOP, reset ou saída antecipada (`visible_boot_test=PASS`).
Isso comprova apenas o primeiro frame. A captura final, após 62 s de desktop,
mostra `tick50=4`, `frame=5`, teclado/rato `0`, INPUT/PCKBD/PCI e AT_WINI
aguardando. O ciclo não atingiu sequer 20 timeouts durante o restante ensaio;
portanto o congelamento do desktop também é reproduzível nessa execução QEMU,
apesar de o processo QEMU continuar ativo. A causa exata ainda não foi isolada.

Evidências: [`resultado`](./_tools/test-results/girotron-uiW-smp-freeze-diagnostic-eof-recovery-4cpu-60s-post.results.txt),
[`captura`](./_tools/test-results/girotron-uiW-smp-freeze-diagnostic-eof-recovery-4cpu-60s-post.png),
[`serial`](./_tools/test-results/girotron-uiW-smp-freeze-diagnostic-eof-recovery-4cpu-60s-post.serial.log)
e [`comando QEMU`](./_tools/test-results/girotron-uiW-smp-freeze-diagnostic-eof-recovery-4cpu-60s-post.qemu-command.txt).
O QEMU não emula o BIOS 2014 nem a Radeon R7 do HP. Ainda não houve teste no HP
ou foto real. Não declarar o congelamento corrigido: esta imagem é a candidata
para recolher o estado visível no equipamento.

Uma execução anterior com limite de 65 s foi marcada FAIL porque ainda não
mostrava o desktop; na mesma linhagem, a captura final apareceu aos 69 s e a
repetição agora aos 74 s. Portanto, aquele limite curto foi um falso negativo
por timeout, não prova de pane SMP. Tentativas históricas que não chegaram à
interface pertencem a outras imagens/estados de patch e não devem ser
combinadas com esta candidata final.

Esta aprovação é **somente SMP + interface no QEMU**. PAE e AVX não fazem parte
desta imagem final nem estão aprovados por este resultado. A imagem continua
limitada ao caminho i386 sem PAE/RAM acima de 4 GiB; validação no HP EliteDesk
705 G1 permanece pendente.

## Histórico — antiga base R46 e candidatas v13 (substituídas)

Os registros a seguir descrevem decisões e testes anteriores à designação da
base HID-proof. Não use suas regras antigas de linhagem para iniciar novas
imagens.

A R46 continua sendo a base canônica de referência; as candidatas VBE derivam
da v4 (derivada da R46) para manter os módulos atuais. O `BOOT.CFG` é
obtido explicitamente da imagem uiW, que contém o helper key. A imagem uiW
inteira não é usada como base. O `BOOT.CFG` de uiW e v4 foi comparado
byte a byte e tem SHA-256
`3c5342c0fc15f64c8d0f126935dca733cb089fe5d5e1fd80558769bf01c7c77f`.
Desde a v3, esse menu é preservado, mas o comando VBE da entrada padrão é
`vesa on`; a v4 acrescenta a inicialização tardia de input e remove o texto
de carregamento do framebuffer.

O construtor mantém SMP de quatro CPUs e AVX/SYS_AI ativos. Os testes só podem
começar após `/var/run/girotron.desktop.ready`, publicado pelo desktop depois
de `flush_framebuffer()` confirmar o primeiro frame. O RC registra explicitamente
essa ordem.

A candidata v4 passou por extração, conferência de componentes e boot gráfico
no QEMU com eventos de teclado e mouse injetados antes do primeiro frame. O
teste não substitui a validação no HP EliteDesk, e o teste SMP não concluiu
nessa execução.

### Candidata reconstruída — validação QEMU concluída

- Saída: `girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1.img`
- Tamanho: `185597952` bytes
- SHA-256: `c90385857e87c932abda9fffedda0ad15ff31e67d667d69809102627939e5346`
- Base de módulos: v4, SHA-256
  `687a5ff0f19e6c5a14c89be9fde7f0dedf91703b866eeed330392c3b6e28e2ef`
- Origem selecionada do `BOOT.CFG`: uiW, SHA-256 da imagem
  `cea038ec0ad588c54091334dee080d1f2783e0ff37d3e6cc3399be6aab8931f6`.
- O `BOOT.CFG` extraído da saída tem 2044 bytes e SHA-256
  `3c5342c0fc15f64c8d0f126935dca733cb089fe5d5e1fd80558769bf01c7c77f`.
- O `BOOT` atualizado (96.908 bytes) contém o boot monitor recompilado; o
  `KERNEL` (214.840 bytes) permanece idêntico ao da v4. `MOD06_MEMORY` foi
  reconstruído junto com o RAM-root. Os outros módulos listados abaixo são
  idênticos aos da v4.

| Arquivo ISO | Bytes | SHA-256 |
|---|---:|---|
| `BOOT` | 96908 | `a07c6380fcbab9fca1bae333fae7bf1f26e2a42b4159ef355a65b4eb7f099528` |
| `KERNEL` | 214840 | `df856404bbad02d8ff976f8e3601286e5a56b556dd951020c3d2a3519447bfbd` |
| `MOD01_DS` | 76373 | `9397cf9f92cbad21ec84c55ba196b39b57c7a7cc2226b6771f72fb5dbc857245` |
| `MOD02_RS` | 104743 | `1f5d58f3f6d8904a11bf3d35313535ae2e1abb1633c6ff2cbd74d56affa75db7` |
| `MOD03_PM` | 86664 | `ff017a60833d434608256615475aae7dfe1b8b6789dbce7f80bc66626d8f0205` |
| `MOD04_SCHED` | 43985 | `369e176cc9e85de094416cb85dd3edc45f7a6443cf60b512b858f77600c00243` |
| `MOD05_VFS` | 190895 | `1de61d662b457d5ff365e3e11af7cff0c577c16a8a8c7091de17a2357e612c9c` |
| `MOD06_MEMORY` | 85034600 | `f90b756a9aa1c2af4675041b917142bfeae45d1dde0b3b465d029ef49129ec0c` |
| `MOD07_TTY` | 90818 | `db4e23ffdd8aec0bb4f37807f56585df1e89c9ec899ffc16dd06e450f137a714` |
| `MOD08_MFS` | 124357 | `9c0c41246795e109d73a04149dfd32f9cb6728e49ddffda215e35331927e755d` |
| `MOD09_VM` | 125200 | `0e233f53ac4be1104b9c97186337e4d2a4e56a1a81d8e60858366142118ce00a` |
| `MOD10_PFS` | 315553 | `dc43e9f0b6e3f8441e53a44670f9a750e63b80c26015818452e0e5705d22d9a6` |
| `MOD11_INIT` | 395473 | `e87c5a0a101357d2859bd2a3506e0ecdc086025b8d266db1c101e7f66d63f50e` |

O teste automatizado do empacotador passou (10 casos), incluindo a seleção
byte a byte do `BOOT.CFG` doador e a preservação do tamanho do registro ISO.

No QEMU (Haswell, quatro CPUs, xHCI), duas execuções repetidas capturaram o
desktop completo em 1024x768; em ambas, o executor reconheceu o primeiro frame
após 70 segundos e o teste SYS_AI passou, incluindo migração aos CPUs 1–3 e
retorno ao BSP. O serial confirma `starting after first framebuffer frame`,
`all four CPUs online` e `SYS_AI_KERNEL_TEST: PASS`.
Evidências:
[`girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1-repeat-2.png`](./_tools/test-results/girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1-repeat-2.png),
[`girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1-repeat-2.serial.log`](./_tools/test-results/girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1-repeat-2.serial.log),
[`girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1-order-check.png`](./_tools/test-results/girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1-order-check.png)
e
[`girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1-order-check.serial.log`](./_tools/test-results/girotron-15b-v13-uiw-bootcfg-vbe-smp4-avx-sysai-v1-order-check.serial.log).

Uma primeira coleta, feita antes do executor reconhecer o marcador explícito
do primeiro frame, terminou sem `desktop_seconds` e não registrou a conclusão
de `AI_PIN_SELF` no CPU 1; as duas repetições seguintes passaram. O executor
agora reconhece esse marcador e o teste cobre esse comportamento.

O teste AVX, ativo depois do primeiro frame, registrou os seis `AVX_CHECK` com
`match=yes` e `AVX_TEST_PROCESS: exited=0`, mas o processo externo terminou
com status `240`; o RC corretamente registrou `FAIL`. A anomalia do status
externo AVX permanece pendente.

### Candidata v2 — execução com modo VBE explícito

- Arquivo: [`girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.img`](./_tools/downloads/girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.img)
- SHA-256: `c041f8c3bec7dd1361c2b53574f023e987e87878b2a4aa64febfae2af8dbab06`
- Derivada da v4; `BOOT.CFG` da uiW mantido. O `BOOT` recompilado tem
  97.324 bytes (SHA-256
  `effc30eb70fa644ba52bc02e8344fe0b8ba51c4869dc2abb57d176ca7a262331`);
  o `KERNEL` é idêntico ao da v4; `MOD06_MEMORY` tem 85.034.656 bytes
  (SHA-256 `a01f469224967983fd650daccdf83ebc127436bd33e7807065d1884d99f45480`).
- QEMU Haswell, 4 CPUs, xHCI: desktop visível em 1024x768, primeiro frame
  reconhecido após 84 s; a execução terminou após 205 s. Captura:
  [`girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.png`](./_tools/test-results/girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.png).
- O teste AVX repetiu as seis comparações com `match=yes` e
  `AVX_TEST_PROCESS: exited=0`, mas o processo externo retornou `240` e o RC
  registrou `SYS_AI AVX_CONTEXT_TEST: FAIL`. O SYS_AI começou após o primeiro
  frame e informou quatro CPUs online, mas não chegou a `SYS_AI_KERNEL_TEST:
  PASS` nesta execução; o log terminou durante a sequência de inicialização/
  pinning. Não declarar esses testes aprovados nesta candidata.
- O `BOOT.CFG` seleciona explicitamente `vesa 1024x768x32`; portanto, esta
  execução comprova o caminho VBE/LFB explícito, não a nova seleção automática
  EDID de `vesa on`.
- Evidências: [`girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.serial.log`](./_tools/test-results/girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.serial.log)
  e [`girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.results.txt`](./_tools/test-results/girotron-15b-v13-vbe-edid-fallback-smp4-avx-sysai-v2.results.txt).

### Candidata final v3 — seleção EDID automática validada

- Arquivo: [`girotron-15b-v13-vbe-edid-auto-smp4-avx-sysai-v3.img`](./_tools/downloads/girotron-15b-v13-vbe-edid-auto-smp4-avx-sysai-v3.img)
- Tamanho: 185.597.952 bytes; SHA-256:
  `19cace7a8f8214ed53d9c17e310aa947b2dca814eba2ff3f599cdb2b45a3c6483`.
- Em relação à v2, só o comando VBE da entrada padrão de `BOOT.CFG` mudou
  para `vesa on`; os outros menus e módulos foram preservados.
  `BOOT.CFG`: 2044 bytes, SHA-256
  `4a7b7e0e233b89ea05730649800b8a8a9abf758b6273b40e0f84371a564d0b2f`.
- QEMU Haswell/4 CPUs/xHCI: EDID selecionou 1280x800, desktop visível após
  73 s, e `SYS_AI_KERNEL_TEST: PASS` confirmou execução nos CPUs 1–3. O teste
  AVX preservou as comparações e o filho saiu com 0, mas o processo externo
  ainda retornou 240 (`SYS_AI AVX_CONTEXT_TEST: FAIL`).
- O teste foi executado numa cópia temporária com `vesa on`; o hash da cópia
  foi comparado com a imagem v3 e é idêntico. Evidências:
  [`girotron-vbe-edid-on-smoke.png`](./_tools/test-results/girotron-vbe-edid-on-smoke.png),
  [`girotron-vbe-edid-on-smoke.serial.log`](./_tools/test-results/girotron-vbe-edid-on-smoke.serial.log)
  e [`girotron-vbe-edid-on-smoke.results.txt`](./_tools/test-results/girotron-vbe-edid-on-smoke.results.txt).

### Candidata v4 — input adiado e sem logs gráficos de arranque

- Arquivo: [`girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4.img`](./_tools/downloads/girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4.img)
- Tamanho: 185.597.952 bytes; SHA-256:
  `a2c82a56df40bba0ac64a69437d56610823986c954bbce9918ba30ce78d75803`.
- Derivada da v3, mantendo o `BOOT.CFG` (2044 bytes, SHA-256
  `4a7b7e0e233b89ea05730649800b8a8a9abf758b6273b40e0f84371a564d0b2f`),
  o kernel SMP e o modo padrão `vesa on`. O `MOD06_MEMORY` atualizado tem
  85.033.936 bytes e SHA-256
  `0f1bbc004fc0a9d54782f34e8e8ad89e137ed808ccb15e9c28a39830d816edce`.
- Correção de ordem: no boot gráfico normal, o RC não inicia mais `input` e
  `pckbd` antes do primeiro frame. Um worker espera
  `/var/run/girotron.desktop.ready` (publicado após o `flush_framebuffer`) e
  só então inicia esses serviços. O desktop tenta reabrir os dispositivos
  enquanto eles ainda não existem.
- Após abrir o framebuffer, o desktop agora o limpa com uma cor uniforme,
  removendo o texto anterior. Os painéis que copiavam linhas de log para a
  tela foram removidos; os registros em arquivo/serial continuam disponíveis
  para diagnóstico.
- QEMU Haswell/4 CPUs/xHCI: o executor tentou enviar tecla e evento de mouse
  após o handoff VBE e antes do primeiro frame. O desktop apareceu em
  1280x800 após 68 s; o serial registra o início de `input` somente após
  `first framebuffer frame; starting input`. A tentativa não comprova que os
  eventos chegaram aos drivers/desktop do guest; `input_rounds_sent=0` no
  relatório refere-se às rodadas de input pós-desktop, não à tentativa
  pré-frame. O comando QEMU gravado usa `-machine pc` (i8042 ligado), embora
  o relatório antigo diga `i8042=off`; esse campo era fixo e foi corrigido no
  executor para execuções futuras. A captura não contém painel de logs:
  [`girotron-vbe-input-late-v4-early-key-mouse-long.png`](./_tools/test-results/girotron-vbe-input-late-v4-early-key-mouse-long.png).
- Limite da prova: `SYS_AI_KERNEL_TEST` iniciou, mas não chegou a PASS antes
  do fim dessa execução; o teste AVX ainda registrou status externo 240. A
  execução não registrou panic/reset; isso não confirma comportamento no
  hardware físico nem a entrega dos eventos pré-frame.
- Evidências: [`girotron-vbe-input-late-v4-early-key-mouse-long.serial.log`](./_tools/test-results/girotron-vbe-input-late-v4-early-key-mouse-long.serial.log),
  [`girotron-vbe-input-late-v4-early-key-mouse-long.results.txt`](./_tools/test-results/girotron-vbe-input-late-v4-early-key-mouse-long.results.txt)
  e [`girotron-vbe-input-late-v4-early-key-mouse-long.qemu-command.txt`](./_tools/test-results/girotron-vbe-input-late-v4-early-key-mouse-long.qemu-command.txt).

### VBE linear e causas históricas do ecrã preto/congelamento

O caminho de vídeo já segue a arquitetura VBE/LFB solicitada: o bootloader
seleciona o modo antes do kernel, passa metadados validados no handoff
Multiboot, e o char driver `/dev/fb0` autoriza e mapeia o intervalo físico
usando `SYS_PRIV_ADD_MEM` + `vm_map_phys`; o desktop escreve via interface do
driver. Não há aceleração Radeon/2D/3D nem driver proprietário.

Correção aplicada no bootloader: `vesa on` agora prefere a resolução EDID em
32 bpp e tenta RGB565/16 bpp como alternativa; sem modo EDID compatível,
procura 640x480x32/16. Se nenhum modo linear de cor for suportado, mantém o
modo atual/texto VGA e informa o motivo. `vesa <largura>x<altura>` sem bpp
solicita 32 bpp (antes pedia 8 bpp, que o driver `/dev/fb0` não aceita).
Falha de configuração não bloqueia mais o boot por cinco segundos. O menu
atual usa `vesa on`.

Isso não elimina por software uma causa documentada em hardware: BIOS/SMM com
USB Legacy pode reprogramar o modo de vídeo quando processa input, fazendo
aparecer a imagem só após uma tecla. A orientação histórica é testar com USB
Legacy/USB Mouse emulation desligados quando o xHCI nativo conseguir atender
teclado e mouse. Outra regressão distinta tomava/resetava EHCI/OHCI usados
pela emulação PS/2 e matava input em 4–5 s; o `usbd` atual deve evitar esses
controladores legacy por padrão. Ver
[`resalvas-intel-amd.md`](./_tools/resalvas-intel-amd.md). As duas hipóteses
físicas não foram revalidadas no HP com esta candidata.

### INET no arranque

O arranque automático do `inet`/`lwip` está removido de `/usr/etc/rc`, e
`/etc/rc.net` não inicia esses serviços. No desktop, `net_activate()` é
acionado por pedidos explícitos (comando `inet`/`rede`, botão do modal ou
salvamento da configuração de rede), não pelo caminho normal do primeiro
frame. No QEMU da candidata v2, o indicador NET permaneceu apagado na captura.

Há, porém, um estado visual potencialmente enganoso: o construtor ainda inclui
`/etc/girotron-net-enable` na imagem, enquanto o modal de drivers usa a
existência desse arquivo para mostrar “Internet ligada”. Isso não inicia o
serviço por si só, mas pode indicar habilitação antes de `inet` estar ativo;
confirmar o estado operacional pelo marcador `/var/run/girotron-inet.started`
ou pelo estado publicado pelo `netinit`, não apenas pelo arquivo de política.

### Histórico da imagem R46

Imagem de referência para as próximas modificações:

- Arquivo: [`girotron-15b-v13-sysai-window-smp4-avx-r46-final-test-order.img`](./_tools/downloads/girotron-15b-v13-sysai-window-smp4-avx-r46-final-test-order.img)
- Tamanho: `185597952` bytes
- SHA-256: `1222012cbbf2554ba9bdb11517e4f97b43f4e4208ffdbfa9f3bcaaf10da53332`
- Log de verificação: [`girotron-v13-r46-quick-verify.serial.log`](./_tools/test-results/girotron-v13-r46-quick-verify.serial.log)
- Captura da interface: [`girotron-v13-r46-haswell.png`](./_tools/test-results/girotron-v13-r46-haswell.png)

R46 foi construída a partir da base uiW
[`girotron-15b-uiW-eolite-safe-xhci-20261202.img`](./_tools/downloads/girotron-15b-uiW-eolite-safe-xhci-20261202.img) (SHA-256
`cea038ec0ad588c54091334dee080d1f2783e0ff37d3e6cc3399be6aab8931f6`), com
`BOOT.CFG` preservado. Essa relação descreve a origem de R46; **não** autoriza
usar uiW ou outras imagens antigas como base das próximas versões. A base
canônica agora é a própria R46.

### O que R46 comprovou

- O desktop GiroTron chegou ao primeiro frame no QEMU; a captura registra a
  interface visível.
- O teste SYS_AI composto terminou em `SYS_AI_KERNEL_TEST: PASS`. Ele inclui
  migração entre os quatro CPUs e o teste de janela física implementado no
  limite de endereços que o kernel atual consegue mapear.
- O resultado AVX anteriormente registrado como `PASS` não é válido: a
  verificação antiga aceitava o status `240` quando encontrava uma mensagem de
  sucesso. A imagem de auditoria derivada da R46
  (`girotron-15b-v13-sysai-window-smp4-avx-r46-exit-audit-v4.img`, SHA-256
  `687a5ff0f19e6c5a14c89be9fde7f0dedf91703b866eeed330392c3b6e28e2ef`)
  repetiu a prova com critérios estritos e evidências independentes:
  `simd=avx+fma`; os seis registros `AVX_CHECK` (troca de escalonador,
  herança no `fork`, troca no filho, isolamento do pai, handler e retorno de
  sinal) tiveram `match=yes`; e `waitpid` informou `AVX_TEST_PROCESS: exited=0`.
  Apesar disso, o comando externo `/usr/bin/minixai avx-test` terminou com
  status `240`, então o RC registrou `SYS_AI AVX_CONTEXT_TEST: FAIL (status=240)`.
- O `240` é o status que `run_with_timeout` recebeu do `wait` do processo
  externo; não é o status do filho AVX (zero) nem um valor das comparações YMM.
  `minixai_exit.c` substitui `_exit()` e tenta `PM_EXIT`, `SIGKILL` e `pause`,
  sendo uma pista concreta para a anomalia, mas a causa ainda não foi
  demonstrada. Não declarar a prova AVX aprovada até explicar o `240` e obter
  status externo zero. Evidências:
  [`girotron-v13-r46-avx-exit-audit-v4-20261204.serial.log`](./_tools/test-results/girotron-v13-r46-avx-exit-audit-v4-20261204.serial.log),
  [`girotron-v13-r46-avx-exit-audit-v4-20261204.png`](./_tools/test-results/girotron-v13-r46-avx-exit-audit-v4-20261204.png).

### Candidata `exit-audit-v4` da R46: falha reportada em equipamento físico

A candidata v4
[`girotron-15b-v13-sysai-window-smp4-avx-r46-exit-audit-v4.img`](./_tools/downloads/girotron-15b-v13-sysai-window-smp4-avx-r46-exit-audit-v4.img),
SHA-256 `687a5ff0f19e6c5a14c89be9fde7f0dedf91703b866eeed330392c3b6e28e2ef`.
Embora essa mesma imagem tenha desenhado o primeiro frame no QEMU, foi
reportado que no HP EliteDesk 705 G1 (BIOS de 2014, Radeon R7) os módulos
carregam, as ventoinhas aumentam e a máquina reinicia durante a ativação gráfica
/ antes do primeiro frame visível; o comportamento ocorre em portas USB pretas
e azuis. Portanto, a v4 **não está validada para uso nesse equipamento**; o
resultado de QEMU não contradiz nem invalida esse relato. Ainda não há captura
serial, vídeo ou mensagem de panic que identifique se ocorreu reset de kernel,
falha VBE/framebuffer ou outro problema de firmware/hardware.

**Correção do relato pelo usuário (2026-12-04):** a pane/tela escura já está
congelada antes do primeiro frame e a interface não chega a aparecer. O usuário
nunca atribuiu à tecla a causa da pane ou de eventual reinício; não inferir
essa relação a partir das tentativas de input feitas durante a tela escura.

O modo VBE é selecionado pelo bootloader via BIOS antes de iniciar o kernel;
portanto, SMP não pode causar o reset durante a própria chamada BIOS de
seleção do modo. A inicialização dos APs pode, porém, interagir com as etapas
posteriores: publicação do framebuffer pelo kernel/driver, mapeamento de
`/dev/fb0` e escrita do primeiro frame pelo desktop. Sem evidência do estágio
exato do HP, esse caminho continua em investigação.

Foi gerada a v6 sem agendar os testes automáticos
[`girotron-15b-v13-sysai-window-smp4-avx-r46-desktop-isolation-v6.img`](./_tools/downloads/girotron-15b-v13-sysai-window-smp4-avx-r46-desktop-isolation-v6.img),
derivada da mesma base R46 e com `BOOT.CFG` preservado. O usuário já a testou
no HP EliteDesk 705 G1 e confirmou que o GiroTron continua sem aparecer; logo,
os testes AVX/SYS_AI não explicam o reset físico. O serial da execução QEMU não
contém `SYS_AI_KERNEL_TEST` nem `AVX_CONTEXT_TEST`. SHA-256:
`0528842808c659b02545410a8d77259e2e6c91e3a25275f9fac5ceaa1cb76409`.
Ela ainda desenha a interface no QEMU com kernel SMP configurado e quatro CPUs.
Uma repetição com o mesmo kernel SMP mas QEMU limitado a um CPU virtual também
desenhou a interface; são evidências apenas de QEMU, não diagnóstico do reset
físico. Evidências:
[`girotron-v13-r46-desktop-isolation-v6-20261204.serial.log`](./_tools/test-results/girotron-v13-r46-desktop-isolation-v6-20261204.serial.log),
[`girotron-v13-r46-desktop-isolation-v6-20261204.png`](./_tools/test-results/girotron-v13-r46-desktop-isolation-v6-20261204.png),
[`girotron-v13-r46-vbe-smp-isolate-1cpu-full-20261204.png`](./_tools/test-results/girotron-v13-r46-vbe-smp-isolate-1cpu-full-20261204.png).

### Candidata v7: kernel uniprocessador para isolar SMP real

A candidata
[`girotron-15b-v13-r46-vbe-up-kernel-diagnostic-v7.img`](./_tools/downloads/girotron-15b-v13-r46-vbe-up-kernel-diagnostic-v7.img)
usa a mesma base R46 (`1222012c...da53332`), preserva o `BOOT.CFG` original
(incluindo `vesa 1024x768x32`, menu, opções HCI e helper key) e troca apenas o
kernel por uma build realmente sem `CONFIG_SMP`. Os testes automáticos
AVX/SYS_AI também ficam desativados por padrão no construtor. No QEMU, com quatro
CPUs virtuais disponíveis (kernel UP), xHCI e a configuração VBE original,
o primeiro frame apareceu; o serial mostra `GiroTron: launching desktop`.
SHA-256: `667d07f792046f5a886b042d3436f7a9aed5549b5af30db456aa27fec1efbf38`.

Interpretação registrada na época: a v7 foi criada para comparar kernel UP e
SMP. Essa hipótese foi depois corrigida pelo usuário: SMP e `smp_init` não são
o foco; a investigação deve voltar à v4 e concentrar-se no VBE/framebuffer,
mantendo SMP e os testes AVX/SYS_AI ativos. Portanto, a v7 permanece apenas
evidência histórica de QEMU, não é a base nem a candidata atual.
Evidências:
[`girotron-v13-r46-vbe-up-kernel-v7-20261204.serial.log`](./_tools/test-results/girotron-v13-r46-vbe-up-kernel-v7-20261204.serial.log),
[`girotron-v13-r46-vbe-up-kernel-v7-20261204.png`](./_tools/test-results/girotron-v13-r46-vbe-up-kernel-v7-20261204.png).

### Direção corrigida: VBE/framebuffer, derivada da v4 (2026-12-04)

O usuário esclareceu que a hipótese principal não é `smp_init`, SMP nem os
testes AVX/SYS_AI. A investigação volta à v4, mantém o kernel SMP e os testes
automáticos ativos, e concentra a mudança no handoff VBE/framebuffer.

A imagem
[`girotron-15b-v13-r46-vbe-framebuffer-v4-fix-v2.img`](./_tools/downloads/girotron-15b-v13-r46-vbe-framebuffer-v4-fix-v2.img)
foi derivada da v4 (`687a5ff0...6e28e2ef`), preservando `BOOT.CFG`. Seu SHA-256
é `b30b324d6976c63073a1697948754c6e832b7572c4d58633bb850e4adfa6f822`
(185597952 bytes). A primeira tentativa (`v1`) compilou o boot monitor corrigido,
mas o empacotador não o substituiu na imagem. Isso foi corrigido: o construtor
agora troca também o arquivo ISO `BOOT` pelo monitor recém-compilado; a saída
confirma essa troca e que `BOOT.CFG` permaneceu idêntico. A string de diagnóstico
VBE linear está presente no boot monitor dentro da v2. A compilação incluiu o
kernel SMP de quatro CPUs e o teste SYS_AI/AVX foi ativado.

Em `sys/arch/i386/stand/lib/vbe.c`, o bootloader agora usa `LinBytesPerScanLine`
e as máscaras RGB lineares quando a BIOS anuncia VBE 3.0, mantendo os campos
legados como fallback. Antes de ativar o modo, valida endereço linear, pitch,
profundidade e máscaras aceitas pelo driver framebuffer; após o handoff, regista
modo, endereço físico, pitch e máscaras para diagnóstico.

No QEMU (`Haswell`, 4 CPUs, xHCI), a captura final mostra a interface em
`1024x768`; o serial confirma `SYS_AI_KERNEL_TEST: PASS`, os quatro CPUs online
e execução nos CPUs 1–3. O comando AVX mantém a anomalia já conhecida:
as comparações YMM e a saída do filho (`exited=0`) passam, mas o status externo
continua `240`. O executor QEMU não encontrou no serial o marcador de desktop
pronto; a execução longa chegou ao limite de 420 s, embora a captura mostre o
desktop e seja visualmente equivalente à captura anterior aprovada no QEMU.
Esse marcador do executor precisa de reconciliação. Evidências:
[`girotron-v13-r46-vbe-framebuffer-v4-fix-v2-long-20261204.serial.log`](./_tools/test-results/girotron-v13-r46-vbe-framebuffer-v4-fix-v2-long-20261204.serial.log),
[`girotron-v13-r46-vbe-framebuffer-v4-fix-v2-long-20261204.png`](./_tools/test-results/girotron-v13-r46-vbe-framebuffer-v4-fix-v2-long-20261204.png),
[`girotron-v13-r46-vbe-framebuffer-v4-fix-v2-long-20261204.results.txt`](./_tools/test-results/girotron-v13-r46-vbe-framebuffer-v4-fix-v2-long-20261204.results.txt).

Isto confirma o boot gráfico no QEMU, não no HP EliteDesk 705 G1. A v4 e a
derivada ainda não foram validadas fisicamente; o reset no HP continua pendente
até testar esta imagem e recolher evidência serial/vídeo do equipamento.

### O que R46 não comprovou

- Não houve validação da R46 em computador físico.
- FAT/NTFS do Eolita, AHCI, input/USB em hardware e compatibilidade com outros
  controladores não foram validados nessa imagem. Há relatos anteriores de
  montagem FAT/NTFS e congelamento de input; não declarar esses problemas
  resolvidos com base em testes de host ou em imagens uiT/uiU/uiV.
- Testes antigos de HDC, USB, AHCI, Eolita ou montagem pertencem aos arquivos
  e às imagens indicados em seus relatórios. Não são evidência automática de
  funcionamento na R46.

## 2. Estado da base e limites de 32 bits/PAE

A base R46/v13 usa o kernel MINIX i386 sem PAE ativo. As observações abaixo
descrevem essa base; a candidata experimental mencionada ao fim da seção ainda
não tem suporte PAE ponta a ponta validado. Em consequência, na base:

- `phys_bytes` no i386 tem largura de 32 bits; endereços físicos acima de
  `0xffffffff` não podem ser representados de ponta a ponta nas interfaces
  atuais.
- O mapa de memória do kernel trunca regiões no limite de 4 GiB.
- O boot e o kernel usam diretórios de páginas e entradas de 32 bits, com
  páginas grandes de 4 MiB (PSE). `vm_enable_paging()` ativa PSE, não PAE.
- O servidor de memória virtual (internamente chamado VM), os walkers de
  página, a troca de CR3, as cópias físicas e
  partes da ABI também assumem endereços físicos de 32 bits.
- `AI_QUERY` reporta `pae=0` e `phys_high=0`. Esses valores não devem ser
  alterados para simular suporte.
- O teste de janela física da R46 repetiu três vezes alocar, vincular, ler,
  deslizar, escrever através da janela, rejeitar offset fora da arena, confirmar
  `EBUSY` ao tentar desmontar arena vinculada e liberar. Foi exercitado somente
  dentro do espaço físico atualmente endereçável; não valida RAM acima de 4 GiB
  nem ownership entre processos.
- Dispositivos DMA com limite de 32 bits ainda exigirão buffers baixos ou
  *bounce buffers* se a memória alta vier a ser usada.

PAE real em processos de 32 bits exige uma migração coordenada: PDPT e
entradas de página de 64 bits, ativação segura durante o boot, paginação do
kernel e do servidor de memória virtual, alocação e mapeamento temporário de páginas altas, cópias
físicas, interfaces/ABI, inicialização dos CPUs secundários e política de DMA.
Só reportar `pae=1` e um limite físico acima de 4 GiB depois de passar testes
de leitura e escrita numa janela acima desse limite, além do boot SMP e da
interface. **A R46 não oferece acesso a RAM acima de 4 GiB.**

**Atualização da candidata experimental:** o patch PAE ativa PAE no kernel
(`CR4=0x6b0` na sonda), mas a candidata derivada da v13 não chegou ao primeiro
estado do servidor de memória virtual: após 483 s o painel ainda mostrava
`VM WAITING` (rótulo antigo), sem errno ou
endereço de pilha. O QMP registrou CPU 0 em `write_cr4` tentando escrever
`0x406b0` enquanto `CR4` permanecia `0x6b0`; isso aponta para a inicialização
`OSXSAVE`/AVX em `fpu_init()` como hipótese, ainda não confirmada. Portanto,
os limites abaixo descrevem a base R46/v13 ou requisitos ainda não validados;
não se declara PAE completo, RAM alta, boot do servidor de memória virtual nem
desktop nessa candidata.

## 3. Limitações e trabalho em aberto do projeto

| Área | Estado atual | O que falta para declarar concluído |
|---|---|---|
| Desktop e aplicativos | A R46 mostrou o primeiro frame no QEMU; isso não valida todas as interações ou programas. | Testar teclado, mouse, janelas, dock e aplicações na imagem atual. |
| Console do dock | Há relato histórico de congelamento ao abrir; esse fluxo não foi revalidado na R46. | Reproduzir com logs e corrigir sem bloquear o desktop. |
| Vídeo e firmware | A linha usa BIOS/Legacy e framebuffer VBE genérico; derivada v4 com campos lineares VBE 3.0 mostrou a interface no QEMU, mas não foi testada no HP; não há driver Radeon RX 7xxx nem prova UEFI/Secure Boot. | Validar a derivada v4 no HP e obter o estágio exato do reset; ampliar suporte de hardware/firmware. |
| Persistência/HDC | HDC é um serviço em espaço de usuário; o journal cru não equivale a uma raiz persistente ou a um filesystem geral. | Validar a persistência separadamente sem formatar mídia de utilizador. |
| PAE e RAM acima de 4 GiB | R46/v13 reportam `pae=0`, `phys_high=0`; candidata experimental ativa PAE (`CR4=0x6b0`), mas permanece em `VM WAITING` (rótulo antigo) antes de `VM INIT` (rótulo antigo). RAM acima de 4 GiB não foi provada. | Corrigir o bloqueio de inicialização, completar o boot do servidor de memória virtual/SMP/desktop e testar leitura/escrita e integridade numa janela acima de 4 GiB antes de alterar os indicadores. |
| Janelas físicas SYS_AI | R46 passou alocação/vínculo/leitura/slide/escrita/offset inválido/`EBUSY`/liberação, três vezes, na faixa atual. | Testar RAM acima de 4 GiB após PAE e completar testes de ownership entre processos. |
| SMP | A candidata separada `girotron-15b-uiW-smp-final-4cpu.img` mostrou o desktop após 74 s com QEMU `-smp 4`; QMP na imagem de hash idêntico registrou os três APs online. | Validar no hardware-alvo e repetir após mudanças de paginação. Não confundir esta candidata com a base R46. |
| AVX | Não aprovado: a auditoria anterior encontrou comparações YMM corretas e filho com saída 0, mas o comando externo retornou 240. A candidata SMP final não declara AVX. | Explicar o status externo e repetir a prova com retorno externo zero. |
| Eolita FAT/NTFS | Há correções e testes de biblioteca/host em registros de imagens anteriores; montagem real na R46 não está validada. | Testar unidades FAT e NTFS na R46, guardar logs e códigos `FAT=`/`NTFS=`. |
| AHCI | Houve ensaios em imagens anteriores; disponibilidade na R46 não está confirmada. | Verificar o driver e a unidade no QEMU e no hardware, sem extrapolar resultados antigos. |
| USB e input | R46 herdou a política segura xHCI da base; R46 não foi validada em hardware. | Verificar teclado, mouse, hot-plug e ausência de congelamento no equipamento real. HCD legado continua opt-in para proteger a emulação PS/2 do BIOS. |
| Hardware físico | Sem ensaio físico da R46 registrado. | Recolher sonda completa, logs e modelo/configuração do PC. |
| Boot | Linha atual é BIOS/Legacy conforme a base. | UEFI/Secure Boot não estão demonstrados. |
| Rede | O arranque automático do `inet` permanece proibido pela política do projeto. | Ativação e configuração são manuais; validar por separado quando necessário. |
| MINIXAI/modelo | `dt_rank` é aceite mas ignorado; o BPTT é truncado a um passo; os testes de threads usam escalonamento cooperativo e não demonstram paralelismo do modelo. | Tratar como limites algorítmicos/da compatibilidade, não como funcionalidades comprovadas pela imagem R46. |

## 4. Regra de linhagem vigente

1. Partir somente de
   `girotron-15b-hid-proof-ohci-interrupt-idle-v1.img`, cujo SHA-256 integral é
   `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`.
2. Preservar como origem o `BOOT.CFG` da mesma imagem; não importar menu ou
   opções de R46, v13, v4 ou outra imagem.
3. Criar saída com nome novo, nunca sobrescrever a base; registrar hashes da
   imagem, de cada módulo, de BOOT.CFG e dos fontes/patches efetivamente usados.
4. Os builders principais recusam um hash de base diferente do canônico e
   verificam a fonte de BOOT.CFG. O inventário informa a lacuna de proveniência
   dos patches históricos em vez de afirmar uma associação não demonstrada.
5. Relatórios em `_tools/test-results/` permanecem vinculados à imagem,
   hardware, controlador e teste identificados; não transferir um resultado
   para outra imagem.
6. Para cada nova imagem, registrar base/hash, alterações, manifesto, resultado
   serial, captura, configuração QEMU e limitações ainda abertas.

## 5. Próximas etapas

1. Testar a derivada v4-fix-v2 no HP EliteDesk 705 G1. Se ainda reiniciar,
   capturar o estágio final por serial/vídeo e variar apenas o modo VBE ou o
   caminho framebuffer.
2. Corrigir o marcador de desktop do executor QEMU e investigar o status AVX
   externo `240`, sem desativar os testes.
3. Implementar PAE de ponta a ponta ou manter explicitamente o limite de 4 GiB;
   nunca alterar somente os indicadores.
4. Validar Eolita FAT/NTFS, AHCI e input/USB na imagem atual, separadamente em
   QEMU e no hardware disponível.
4. Atualizar os registros só com evidência específica da nova imagem e manter
   os resultados antigos na seção histórica.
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