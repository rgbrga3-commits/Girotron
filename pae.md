# PAE no GiroTron MINIX

Atualizado em 2026-12-08 21:14:00 -03:00.

Este documento descreve a implementacao PAE desta arvore: o caminho de
inicializacao, as tabelas de paginas, a propagacao de enderecos fisicos de 64
bits, os mapeamentos e o codigo de diagnostico associado. Ele e um guia de
leitura; os patches em `minix/patches/` continuam sendo as fontes canonicas
compiladas. Nao remova nem substitua os patches por este documento.

## Referencia unica e estado de continuidade (2026-12-08 21:14 -03:00)

A unica base permitida para as proximas correcoes continua sendo a v69:
[`girotron-pae-v69-v67-input-usbd-trace-visible.img`](./_tools/downloads/girotron-pae-v69-v67-input-usbd-trace-visible.img),
SHA-256 `0825c7766762edae70ebfd431685bbe949729dab7782eb2aa9a56d1982cd9dc7`.
O `BOOT.CFG` de referencia tem 2044 bytes e SHA-256
`1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd`.
Nao combinar modulos de outras imagens nem trocar `BOOT`/`BOOT.CFG`.

A ultima imagem realmente montada e testada e a v86:
[`girotron-pae-v86-v69-pci-init-debugcon.img`](./_tools/downloads/girotron-pae-v86-v69-pci-init-debugcon.img),
SHA-256 `8134f09944940d3e8f4b8c9bb73f882d73219691fb4f8fc10e67d52e2ce61f89`.
Ela e uma candidata de diagnostico, **nao uma imagem aprovada para teclado ou
rato**. O manifesto integral e
[`girotron-pae-v86-v69-pci-init-debugcon.img.modules.json`](./_tools/downloads/girotron-pae-v86-v69-pci-init-debugcon.img.modules.json).

### Estado de todos os modulos da v86

Base do manifesto: v69 acima. Somente `MOD06_MEMORY` mudou; `BOOT`, `KERNEL` e
`MOD01_DS` a `MOD05_VFS`, `MOD07_TTY` a `MOD11_INIT` permanecem byte a byte
iguais aos da v69.

| Modulo | Estado vs. v69 | Bytes | SHA-256 |
|---|---|---:|---|
| `BOOT` | preservado | 97 828 | `d2709ef90de3b6ba1507cdca00947a3a3cc20eb5936b8c5754da09cbdd3195f5` |
| `KERNEL` | preservado | 255 925 | `25149c463ec11a8f46d754ed36a170a5a14cb7afc09af92be6704aec16d4b37b` |
| `MOD01_DS` | preservado | 76 373 | `9397cf9f92cbad21ec84c55ba196b39b57c7a7cc2226b6771f72fb5dbc857245` |
| `MOD02_RS` | preservado | 107 640 | `96164b9498a3e370adc53b49852e315a2d1a6a7f23f7161278348c7986d7d56c` |
| `MOD03_PM` | preservado | 86 694 | `aeafb68e0cffc6fd8d1172f671463abb86d861da70ec60102add2157f9c98c72` |
| `MOD04_SCHED` | preservado | 43 985 | `369e176cc9e85de094416cb85dd3edc45f7a6443cf60b512b858f77600c00243` |
| `MOD05_VFS` | preservado | 190 117 | `fdb71a873700baedc2817dc313547b8cb0fc8da77003ad7c8d6531d91bda8a8b` |
| `MOD06_MEMORY` | **alterado** | 108 791 560 | `437fd7b187248ccbd83b5fba86212331aa119c917566026650aecb6953f0bc57` |
| `MOD07_TTY` | preservado | 91 136 | `eeb9e6cf9c790888a3662483b6933a4ed689ae21b852a4f96d32481ad02ca5a5` |
| `MOD08_MFS` | preservado | 124 357 | `9c0c41246795e109d73a04149dfd32f9cb6728e49ddffda215e35331927e755d` |
| `MOD09_VM` | preservado | 130 000 | `24f290f60d8324e10e3052d9d6d78c2f0c871fd146730a7883244265f55a1e95` |
| `MOD10_PFS` | preservado | 315 553 | `dc43e9f0b6e3f8441e53a44670f9a750e63b80c26015818452e0e5705d22d9a6` |
| `MOD11_INIT` | preservado | 397 084 | `0c335acb6b04d887b1f30ad27b8bd1956920f0c63cacd7a2ba21e19085d10831` |

O manifesto confirma `changed_modules=["MOD06_MEMORY"]`,
`boot_config_matches_base=true` e `boot_config_matches_source=true`. A imagem
doadora de RAM-root foi
`girotron-pae-v86-v69-pci-debugcon-donor.img` (SHA-256
`e241be842972e352a57fc3da6165db5beb853fa93cfa07728f55d0d28b988475`); somente
seu `MOD06_MEMORY` entrou na v86. O kernel PAE/clock e os demais modulos vieram
da v69, nao do doador.

### Ultimo teste visivel e diagnostico

Foi feita uma execucao visivel da v86. Perfil: HP EliteDesk 705 G1 / BIOS 2014
/ Radeon R7 como alvo aproximado; QEMU Q35/ICH9 + SeaBIOS + ATI VGA (nao e a
placa/BIOS reais), TCG, 4 CPUs, `Opteron_G5,-avx`, 1 GiB, `i8042=off`,
`qemu-xhci`, USB HID keyboard + mouse, snapshot de disco e `BOOT.CFG` selecionado
com `6,enter` (xHCI forcado). QEMU estava configurado com `-rtc base=localtime`
em 2026-12-08; a interface, porem, mostrou `01-01-2013 00:03:30`, uma
inconsistencia de relogio a verificar.

- Resultado: desktop visivel por 61 s, amostras iniciadas aos 203 s e tres
  rondas de eventos enviadas pelo QEMU. Isso aprova apenas visibilidade, nao
  entrada.
- Captura:
  [`girotron-pae-v86-v69-pci-init-debugcon.png`](./_tools/test-results/girotron-pae-v86-v69-pci-init-debugcon.png),
  SHA-256 `71bf30a70ec1b27ab42ab4061f63f068a91d650d4994965109b0b54376b25c81`.
- Resultado e comando:
  [`girotron-pae-v86-v69-pci-init-debugcon-visible.results.txt`](./_tools/test-results/girotron-pae-v86-v69-pci-init-debugcon-visible.results.txt)
  e
  [`girotron-pae-v86-v69-pci-init-debugcon-visible.qemu-command.txt`](./_tools/test-results/girotron-pae-v86-v69-pci-init-debugcon-visible.qemu-command.txt).
- O ecra mostra `USBD-TRACE: forced controller unavailable; retrying safe auto
  policy`, `Initializing PCI XHCI host controller`, contadores USB-HID/K/M em
  zero e nenhum marcador `INPUT_INIT`. A causa operacional observada nesta
  execucao e que o xHCI forcado nao ficou disponivel; o fallback seguro nao
  ativou um HCD para os dispositivos USB do QEMU.
- O debugcon do RS registra os pedidos de `input`, `usbd` e `pckbd` com
  `success=0`, `handler_return=0` e `reply_done=0`, mas o RC exibiu `exit=127`.
  Portanto, `127` ainda nao prova que RS recusou o arranque. Com `i8042=off`,
  `pckbd` e o caminho PS/2 nao sao criterio para aprovar USB.

### Estado do codigo-fonte apos o ultimo teste

Estas alteracoes foram feitas **depois** da v86; nao estao dentro dela, nao
foram ainda incorporadas em uma nova imagem e nao foram validadas no QEMU:

- [`Run-GiroTron-QEMU-Image.py`](./_tools/Run-GiroTron-QEMU-Image.py#L43):
  HCD padrao do teste mudou para OHCI, para nao repetir a selecao xHCI que
  falhou; os outros HCD continuam selecionaveis explicitamente.
- [`girotron_x86.rc`](./minix/releasetools/girotron_x86.rc#L583):
  pedidos RS_NOBLOCK de `input`/`pckbd` passam diretamente, sem o wrapper
  `run_with_timeout`, cuja espera reportou 127 apesar das respostas RS de
  sucesso. O timeout permanece para os outros servicos.
- Testes alterados:
  [`test_run_girotron_qemu_image.py`](./_tools/tests/test_run_girotron_qemu_image.py#L362)
  e [`test_girotron_sonda.py`](./_tools/tests/test_girotron_sonda.py#L208).
- Validacao desta edicao: os 42 testes do runner passaram; `sh -n` do RC
  passou. A suite `test_girotron_sonda.py` teve 46/48 aprovados; os dois erros
  sao as verificacoes preexistentes de `/usr/bin/ps` e escrita direta em
  `/dev/tty00`, fora das linhas alteradas. Nenhum build ou boot da imagem
  seguinte foi iniciado.

### Proxima montagem: instrucoes sem ambiguidade

1. Usar **somente** a v69 como `reference`; reconstruir um unico doador
   `MOD06_MEMORY` a partir do codigo desta arvore com
   [`Build-GiroTron-RAMRoot-Image.sh`](./Build-GiroTron-RAMRoot-Image.sh).
2. Montar a proxima candidata com
   [`replace_girotron_ramroot.py`](./_tools/replace_girotron_ramroot.py),
   `--preserve-boot-config`, base v69 e o doador recem-gerado. O manifesto
   esperado deve dizer `changed_modules=["MOD06_MEMORY"]`; todos os outros
   modulos, `BOOT` e `BOOT.CFG` ficam preservados, e o SHA de `BOOT.CFG` deve
   continuar `1d4fad30...a4515cd`.
3. Fazer uma unica execucao QEMU visivel da nova candidata, com
   `--usb-controller ohci --auto-select-boot-hcd` (menu 4), HID keyboard e
   mouse, RTC `localtime`, e aguardar/capturar depois de pelo menos 60 s de
   desktop. So aprovar se os contadores do guest K e M aumentarem e o log
   mostrar HCD/HID ativos; a deteccao do teclado pelo QEMU nao basta.
4. Se OHCI nao inicializar, preservar os logs e corrigir a deteccao/ativacao
   PCI/HCD antes de outro boot; nao importar modulos de outra imagem e nao
   alterar `BOOT.CFG` para mascarar a falha.

O arquivo temporario de extracao
`_tools/tmp/girotron-pae-v86-root.mfs` nao e uma extracao validada (WSL negou a
montagem e `fsck.minix` rejeitou o formato MFS); nao o usar como fonte. Ele
fica pendente de limpeza pontual.

## Historico: evidencia e linhagem da v67 (2026-12-08 15:31 -03:00)

A imagem
`girotron-pae-v67-v65-clock-input-trace.img` foi montada diretamente sobre
`girotron-pae-v65-v52-input-rebuild-r1.img`, substituindo somente
`MOD06_MEMORY` pelo modulo doador instrumentado da v66. A `KERNEL` da v65,
que contem a correcao de clock introduzida na v64, foi preservada. O manifesto
confirma `changed_modules=["MOD06_MEMORY"]`; `BOOT`, `KERNEL` e `BOOT.CFG`
permanecem iguais aos da v65. O SHA-256 de `BOOT.CFG` e
`1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd`.

- Imagem v67: SHA-256
  `92d8fac48209ddc50d44b0013d71722d573afd86d5993b46c7c45ec56e16f65c`.
- Esse SHA-256 coincide com o arquivo anteriormente chamado v66: a v66 ja
  havia sido montada da mesma v65 com o mesmo doador `MOD06_MEMORY` e a mesma
  preservacao de `BOOT.CFG`. Portanto, v67 e uma nova saida nomeada e testada,
  com manifesto explicito da linhagem v65, mas nao um binario diferente da v66.
- `MOD06_MEMORY` instrumentado: SHA-256
  `01c393d1bd5e4e646b98bbe59676d8aa2678153ab4a0d620b342700606c70651`.
- `KERNEL` com correcao do clock preservada: SHA-256
  `25149c463ec11a8f46d754ed36a170a5a14cb7afc09af92be6704aec16d4b37b`.
- O patch `minix/patches/minix-3.3.0-input-init-trace.patch` registra etapas
  de `input_init()` antes/depois de `ds_subscribe`, `chardriver_announce` e
  `TTY_INPUT_UP` (funcao auxiliar nas linhas 649-667; marcadores nas linhas
  680-717 do patch).

Foi feita **uma unica execucao** desta v67 em QEMU SDL visivel. Perfil:
Q35/TCG, 4 CPUs, `Opteron_G5,-avx`, OHCI e USB HID; boot menu selecionado
para OHCI. O VBE foi detectado aos 179 s; o desktop foi detectado aos 193 s
e permaneceu visivel por 61 s em 11 amostras. O teste automatizado terminou
com `visible_boot_test=true`; o monitor de assinatura do relogio nao detectou
congelamento durante esse intervalo.

- Captura final, feita depois do periodo de estabilidade:
  `_tools/test-results/girotron-pae-v67-v65-clock-input-trace.png`
  (SHA-256 `29ea63a875055441da7e596f84a53cda7f0dc35010dfc17852d22c38bd63bf4f`).
  O PPM correspondente e
  `_tools/test-results/girotron-pae-v67-v65-clock-input-trace.ppm`.
- Resultado: `_tools/test-results/girotron-pae-v67-v65-clock-input-trace-ohci-visible.results.txt`.
- Logs: `_tools/test-results/girotron-pae-v67-v65-clock-input-trace-ohci-visible.serial.log`
  e `_tools/test-results/girotron-pae-v67-v65-clock-input-trace-ohci-visible.debugcon.log`.
- QEMU identificou teclado e mouse USB (`keyboard_ok=true`, `mouse_ok=true`) e
  o runner enviou 3 rondas de input e `tab,enter`. **A entrada funcional no
  guest nao foi aprovada**: os contadores K/M continuam em zero na captura e o
  diagnostico da interface mostra `PCKBD: INDISPONIVEL (RETORNO 127; EXIT 127)`.
  O resultado nao inclui os marcadores `INPUT_INIT` na serial/debugcon; a
  proxima investigacao deve obter `/var/run/girotron-input.log` do guest para
  localizar a ultima etapa concluida. Assim, v67 passou visibilidade e
  estabilidade do relogio por 60 s, mas **nao** concluiu o criterio de teclado.

## Revalidacao visual v52 e criterio de nomes (2026-12-07 20:54:36 -03:00)

A alteracao no runner de visibilidade foi testada e o runner nao declarou
sucesso com uma captura antiga: antes de cada `screendump`, remove o PPM
anterior e exige que a nova captura seja criada. O detector agora aceita 16
cores distintas porque as capturas PPM historicas v51/v52 tem 18 cores; os
limites de proporcao azul, clara e nao-preta continuam inalterados. Os 37
testes unitarios passaram.

As novas capturas usam o nome-base da imagem de entrada e nunca sobrescrevem
capturas anteriores. Para `girotron-pae-v52-service-error-trace.img`, a
primeira captura e `girotron-pae-v52-service-error-trace.ppm`/`.png`; a
segunda e `girotron-pae-v52-service-error-trace-02.ppm`/`.png`, seguida por
`-03`, etc. Os logs e resultados continuam usando o `--prefix` de cada
execucao, e o relatorio registra os caminhos da imagem e da captura.

O teste visual fresco da imagem
`girotron-pae-v52-service-error-trace.img` (SHA-256
`230e9d7591af4e3b5b3732618785d6b7b550a0e0fb0ee39b305c4ec139107c1b`) falhou:
QEMU SDL ficou preto durante 483 s, com zero amostras classificadas como
desktop. Portanto, a captura historica que mostra a interface nao e prova de
que esta imagem a reproduz nem de que sustenta o desktop por 60 s.

- Execucao completa: `girotron-pae-v52-visible-60s-run-20261208.results.txt`,
  `girotron-pae-v52-visible-60s-run-20261208.serial.log`,
  `girotron-pae-v52-visible-60s-run-20261208.ppm` e
  `girotron-pae-v52-visible-60s-run-20261208.png`. O PPM/PNG desta execucao
  estao pretos; `visible_boot_test=false`,
  `visible_screen_samples=0` e QEMU encerrou pelo limite de 480 s.
- Diagnostico visivel de 120 s, sem alterar a imagem:
  `girotron-pae-v52-service-error-trace-qmp-diag-20261208.results.txt`,
  `girotron-pae-v52-service-error-trace-qmp-diag-20261208.serial.log`,
  `girotron-pae-v52-service-error-trace-qmp-diag-20261208.debugcon.log`,
  `girotron-pae-v52-service-error-trace-qmp-diag-20261208.ppm`,
  `girotron-pae-v52-service-error-trace-qmp-diag-20261208.png` e
  `girotron-pae-v52-service-error-trace-qmp-diag-20261208.serial.log.qmp-diagnostic.txt`.
  O serial para apos `terminal probe`, com retorno 127. O debugcon alcanca ACPI
  `init_done`, pedido PCI aceito e a publicacao inicial do framebuffer. O
  QMP mantem `status=running`; EIP `0xf0439652` resolve para `halt_cpu` no loop
  de idle do kernel, e `CR4=0x6b0` confirma o bit PAE. Isso nao prova panic nem
  identifica, por si so, o processo/servico que deixou de avancar.
- A captura historica
  `girotron-pae-v52-visible-ohci-service-error-trace-20261208.png` continua
  preservada como evidencia de uma execucao anterior que desenhou a interface,
  mas os novos ensaios mostram que esse resultado nao e reproduzivel de forma
  consistente. A imagem candidata nao foi modificada: o QEMU usou
  `snapshot=on`.
- A imagem doadora exigida anteriormente,
  `girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4.img`, nao foi
  encontrada em `C:\Users\Windows\Downloads`. O manifesto de
  `girotron-pae-v52-service-error-trace.img` registra `BOOT.CFG` SHA-256
  `1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd`, mas
  nao prova que esse conteudo veio da imagem doadora solicitada. Nao sera
  criada outra candidata ate confirmar o doador ou autorizar preservar o
  `BOOT.CFG` atual da v52.

Alteracoes apenas no runner e nos testes desta etapa:
`_tools/Run-GiroTron-QEMU-Image.py` (detector perto da linha 152, captura
fresca perto da linha 730, selecao do nome de captura perto da linha 953 e
amostragem perto da linha 1117) e
`_tools/tests/test_run_girotron_qemu_image.py` (nomes de captura perto da linha
51, captura fresca perto da linha 73 e deteccao PPM perto da linha 86). O RC
e os modulos PAE continuam exatamente na imagem v52; a falha visual precisa
ser localizada antes de alterar seu fluxo de inicializacao.

## Avancos recentes — v52 como referencia visual historica (2026-12-07 20:26:01 -03:00)

A captura historica da v52 mostra a interface GiroTron no framebuffer em QEMU
SDL visivel. O resultado automatizado, entretanto, continua
`visible_boot_test=FAIL`: o runner nao detectou seu marcador serial de desktop
pronto, e a tela mostra entrada e PCI pendentes. A revalidacao acima nao
reproduziu essa tela; portanto, v52 e apenas uma referencia historica, nao
aprovacao dos testes PAE nem baseline visual estavel.
O codigo de `girotron_x86.rc` foi restaurado para as alteracoes exatas da v52,
mantendo a correcao de timer da v51 e as correcoes PAE anteriores. Nenhuma
imagem ou log posterior foi apagado.

- A v51 foi construida da referencia canonica
  `girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img`
  (SHA-256 `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`),
  com PAE/SMP, 4 CPUs, Q35, `Opteron_G5,-avx`, TCG multi-thread, ATI e OHCI.
  SHA-256 da imagem v51:
  `bbe5a3e24f38c53b4ef59b713e0427ec042304eaa4a4b63e5b892fdf236d0d8b`.
- A v51 rodou em QEMU SDL visivel por 334 s. Sua captura tambem mostra a
  interface, mas o teste nao recebeu o marcador de prontidao. A tela informa
  entrada `/dev/kbdmux` e `/dev/mousemux` indisponivel, PCI com retorno/exit 127
  e USB/HDC aguardando.
  Evidencias: [resultado v51](./_tools/test-results/girotron-pae-v51-visible-ohci-timeout-reap-fix-20261208.results.txt),
  [serial v51](./_tools/test-results/girotron-pae-v51-visible-ohci-timeout-reap-fix-20261208.serial.log)
  e [captura v51](./_tools/test-results/girotron-pae-v51-visible-ohci-timeout-reap-fix-20261208.png).
- A alteracao mantida da v51 em
  [`girotron_x86.rc`](./minix/releasetools/girotron_x86.rc), funcao
  `run_with_timeout()` (por volta da linha 471), encerra o processo timer
  depois de cancelar sua espera. O log v51 confirmou
  `timer wait returned`; isso removeu o bloqueio do wrapper visto na v50 e
  permitiu que o boot prosseguisse ate a interface.
- A v52 (SHA-256
  `230e9d7591af4e3b5b3732618785d6b7b550a0e0fb0ee39b305c4ec139107c1b`)
  mostrou a interface GiroTron na captura visivel e no debugcon o ACPI chegando
  a `init_done`/`sef_init_done`, com pedidos RS de PCI/framebuffer aceitos. O
  runner terminou FAIL e a entrada nao ficou pronta. A versao v52 do RC esta
  restaurada: `probe_terminal()` chama `echo` com continuacao de linha correta
  (linha 528), e, em falha de `service`, despeja ate 20 linhas de diagnostico
  via `terminal_dump()` (por volta da linha 600).
- A v53 (SHA-256
  `422732daab80ef444ccf1990d6dae2afe71861b205342d58d438d973853c2588`)
  teve tela preta: o debugcon parou durante `publish_pci_set_acl`, mas v51 e
  v52 registraram essa etapa com retorno zero; portanto a captura v53 nao
  prova uma falha permanente da ACL PCI. A v54, com SHA-256
  `6123e78c14ef095bfa7c9ef085f971ed741f95f39a9c2dddb1316bba09b92172`,
  tambem ficou preta, embora o ACPI e o pedido inicial de PCI aparecam no
  debugcon. Essas duas execucoes mostram que as variantes da sonda alteraram
  o comportamento/temporizacao do boot e devem ser descartadas, nao usadas
  como novas bases.
- As tentativas v53-v54 foram mantidas apenas como evidencias negativas; o
  codigo-fonte fica na v52. Nenhuma candidata passou no resultado automatizado
  ou validou completamente PAE/SMP/entrada.

## Investigacao atual — erro RS_UP (2026-12-07 15:50 -03:00)

A candidata v37 ainda falha antes da interface. O serial registra que o
servico de framebuffer terminou com `exit=3` e que o pedido `0x700` ao RS
recebeu `ESRCH`; isso, isoladamente, nao distingue um endpoint RS ausente de
uma resposta negativa devolvida pelo proprio RS. A inspecao de
`service.c`/`_syscall` e da dispatch de `RS_UP` confirmou essa ambiguidade.
`start_service()` propaga erros de `create_service()`, `publish_service()` e
`run_service()`, portanto a etapa que falha ainda precisa ser medida.

- v37: SHA-256
  `a4b37f21449f1e0b983d9c3ba1f29b7fdceea1b91c6bf6a588313d604f34f277`;
  teste QEMU visivel OHCI, 4 CPUs, Q35, `Opteron_G5`, TCG: **FAIL** em 334 s,
  tela preta e sem interface.
- Evidencia: [resultado v37](./_tools/test-results/girotron-pae-v37-ipc-dead-destination-diagnostics-visible-ohci-20261207.results.txt),
  [serial v37](./_tools/test-results/girotron-pae-v37-ipc-dead-destination-diagnostics-visible-ohci-20261207.serial.log)
  e [debugcon v37](./_tools/test-results/girotron-pae-v37-ipc-dead-destination-diagnostics-visible-ohci-20261207.debugcon.log).
- `minix/patches/minix-3.3.0-pae-rs-up-stage-trace.patch`: adiciona logs
  imediatamente antes de cada retorno de erro em `do_up()` e apos o despacho
  `RS_UP`. No WSL, as linhas atuais sao `main.c:101` e
  `request.c:27,42,47,55,75`; a instrumentacao nao altera os valores
  retornados.
- `minix/patches/apply-girotron-minix-patches.sh:249,769,1176-1179,2204`:
  registra, valida e aplica o patch. O marcador de
  `pae-rs-endpoint-diag.patch` tambem aceita o marcador do patch sucessor
  `pae-rs-endpoint-debugcon`: a instrumentacao posterior ja ocupa o mesmo
  hunk, e sem esse reconhecimento o wrapper tentava reaplicar um patch
  incompatível com a arvore cumulativa.
- `Build-GiroTron-15b-Final-Image.sh:170-172`: registra o patch e as fontes
  RS alteradas no manifesto como aliases distintos.

Uma nova candidata com os logs de etapa esta em compilacao. A referencia e a
imagem canonica `girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img`
(SHA-256 `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`);
o teste final deve manter SMP e PAE ativos, AVX desligado e verificar a
interface em QEMU visivel. Nenhum resultado de sucesso deve ser inferido ate
que o desktop apareca.

## O que PAE muda — e o que nao muda

PAE (Physical Address Extension) altera o formato das tabelas de paginas x86
de 32 bits e permite ao MINIX representar enderecos fisicos maiores que 4 GiB.
Nesta implementacao, os PTEs/PDEs tem 64 bits, o PDPT tem quatro entradas, cada
diretorio tem 512 entradas e os mapeamentos grandes usam paginas de 2 MiB. O
limite arquitetural representado pelo codigo e 36 bits fisicos (`1ULL << 36`).

O espaco virtual continua sendo de 32 bits: PAE nao transforma este kernel num
sistema de enderecamento virtual de 64 bits e nao garante, sozinho, que toda a
RAM acima de 4 GiB esteja utilizavel. Cada camada precisa preservar os bits
altos e cada mapeamento precisa validar tamanho, alinhamento e overflow.

## Fluxo de inicializacao do kernel i386

1. A rotina de paging confirma suporte de CPU a PAE e a paginas grandes PSE; se
   faltarem, o kernel interrompe o boot com panic em vez de usar tabelas
   incompatíveis.
2. Desliga `CR0.PG` antes de alterar o formato de paging e limpa em `CR4` os
   bits PGE, PSE e PAE. Isso evita mudar a interpretacao das tabelas enquanto
   o paging antigo continua ativo.
3. Liga `CR4.PAE | CR4.PSE`, prepara um PDPT alinhado a pagina e carrega seu
   endereco fisico em `CR3`.
4. Liga `CR0.PG`, depois `CR0.WP`. PGE, quando suportado, e habilitado depois
   do paging. A sequencia importa: o processador deve estar em PAE antes de
   carregar/usar o PDPT.
5. O kernel monta quatro diretorios de pagina de 512 PDEs. O mapeamento inicial
   cobre a faixa virtual de 32 bits usando entradas PAE e paginas grandes de
   2 MiB, preservando a identidade dos enderecos necessarios ao bootstrap.
6. As entradas de 64 bits sao lidas e escritas com helpers apropriados; nao se
   deve truncar um endereco fisico em `u32_t`.

O assembler de entrada tambem liga PAE antes de carregar o PDPT. O codigo de
`vm_enable_paging()` no `pg_utils.c` e essa rotina de entrada precisam concordar
na ordem.

## Memoria fisica e tabelas de paginas

Neste projeto, `VM` e o nome historico do servidor de **memoria virtual** do
MINIX; nao significa maquina virtual. Para evitar essa ambiguidade, esta
documentacao e a sonda visivel usam “memoria”/“servidor de memoria virtual”.
Identificadores internos e nomes de arquivos MINIX, como `servers/vm`,
`vm_map_phys64()` e os patches `pae-vm-*`, permanecem inalterados.

- `phys_bytes` passa a ser um inteiro sem sinal de 64 bits no alvo i386 PAE.
  Conversoes de endereco absoluto/click e estruturas que transportam enderecos
  fisicos precisam manter essa largura.
- Alocacao e inicializacao das tabelas tratam PDPT, diretorios e page tables
  como entradas PAE de 64 bits. O kernel limita enderecos e comprimentos ao
  espaco fisico representavel, verificando overflow antes de somar `addr +
  len`.
- O servidor de memoria virtual do MINIX cria um PDPT e quatro diretorios por
  espaco de enderecamento.
  As paginas que formam essa estrutura sao registradas individualmente. Nao
  se presume que paginas fisicas consecutivas sejam contiguas: cada pagina e
  resolvida com `sys_umap()` e a tabela PDPT e preenchida com os enderecos
  reais retornados.
- O espelhamento dos diretorios PAE para processos que inspecionam as tabelas
  mapeia pagina a pagina. A regiao virtual final do kernel e comparada com
  subtracao (`offset - vaddr < length`), evitando overflow na expressao
  `vaddr + length`.
- `vm_map_phys64()` fornece a API que aceita enderecos fisicos de 64 bits;
  `vm_map_phys()` fica como compatibilidade para chamadas antigas. O driver de
  memoria e os caminhos DDEKit que mapeiam memoria fisica devem usar a API
  larga quando o endereco pode exceder 32 bits.
- O mapa de memoria publicado ao boot/`SYS_AI` informa o estado PAE observado
  no `CR4` e, quando PAE esta ativo, o limite superior de memoria fisica
  anunciado. Isso e informacao de estado, nao um teste de leitura/escrita de
  toda a RAM.

## Patches e responsabilidade

O script de aplicacao e a sequencia oficial dos patches: veja
`minix/patches/apply-girotron-minix-patches.sh` (validacao das opcoes no inicio;
ativacao do conjunto PAE por volta das linhas 1935-1943; extensoes de mapa de
memoria perto das linhas 2056-2059).

| Patch | Funcao |
|---|---|
| `minix-3.3.0-pae-i386.patch` | Nucleo da mudanca: tipos/constantes i386 PAE, tabelas e helpers de 64 bits, bootstrap, mapeamento de paginas, copia/consulta fisica, API `vm_map_phys64()` e estado PAE reportado ao `SYS_AI`. |
| `minix-3.3.0-pae-vm-region-end.patch` | Corrige verificacao de limite de regiao para nao somar endereco e comprimento antes de validar. |
| `minix-3.3.0-pae-vm-scattered-phys.patch` | Faz o servidor de memoria virtual suportar paginas do PDPT/diretorios que nao sejam fisicamente contiguas. |
| `minix-3.3.0-pae-memory-map.patch` | Usa `vm_map_phys64()` no driver de memoria ao mapear paginas fisicas. |
| `minix-3.3.0-ddekit-pae-phys.patch` | Preserva a largura fisica no caminho de mapeamento DDEKit. |
| `minix-3.3.0-pae-framebuffer-map.patch` | Mapeia o framebuffer fisico com tamanho/arredondamento de pagina e flags uncached, para diagnostico em PAE. |
| `minix-3.3.0-pae-vbe-probe.patch` | Adiciona o painel temporario de estado PAE/memoria desenhado no framebuffer e estados do servidor de memoria virtual enviados ao kernel. Instrumentacao, nao parte necessaria do paging normal. |
| `minix-3.3.0-pae-probe-cr3-debug.patch` | Acrescenta valores CR3/PTV/stack e estado de ativacao a sonda. Instrumentacao. |
| `minix-3.3.0-pae-probe-serial.patch` | Regista os estados da sonda no serial. Instrumentacao. |
| `minix-3.3.0-pae-vm-click-index.patch` | Mantem o resultado do alocador de paginas em `phys_clicks` (indice de pagina) para que `NO_MEM` nao seja comparado apos extensao incorreta para `phys_bytes`. |
| `minix-3.3.0-pae-vm-alloc-diagnostic.patch` | Em falha de `alloc_mem()` durante page fault anonimo, regista flags, paginas livres, extents e maior bloco contiguo. Diagnostico; nao corrige a alocacao. |
| `minix-3.3.0-pae-vm-segv-context-diag.patch` | Em caminhos que resultam em `SIGSEGV` por page fault, regista motivo, endereco/regiao/flags e pede stack trace do processo; instrumentacao diagnostica, nao correcao do PAE. |
| `minix-3.3.0-pae-exception-sigsegv-diag.patch` | Regista processo, vetor, codigo de erro, EIP, seletores, EFLAGS, CR2/CR3 e stack trace quando uma excecao nao-page-fault no kernel resulta em `SIGSEGV`; aplicado apenas no conjunto PAE para localizar a falha observada em `/etc/rc`. |
| `minix-3.3.0-pae-signal-source-diag.patch` | Regista o processo corrente e o alvo para cada `SIGSEGV` que passa por `cause_sig()`, distinguindo falha de CPU de sinal emitido por outro subsistema. Instrumentacao temporaria para fechar a lacuna deixada pelo teste v21. |
| `minix-3.3.0-pae-rs-up-stage-trace.patch` | Regista a etapa de `RS_UP` que falha (`permission`, copia, validacao, slot ou inicio do servico) e o resultado final devolvido ao chamador; instrumentacao diagnostica, sem alterar os retornos. |

O patch `pae-i386` tem pontos centrais nos trechos de constantes/tabelas
(`I386_PAE_MAX_PHYS_ADDR`, `I386_PAE_PDPT_ENTRIES`, helpers `i386_pae_read` e
`i386_pae_write`), bootstrap e `vm_enable_paging()`, implementacao de
`vm_map_phys64()` e preenchimento de `SYS_AI.pae`. Os numeros de linha indicam
linhas do arquivo de patch, nao do fonte MINIX depois de aplicado.

## Sonda do framebuffer e VBE

O painel `PAE VBE PROBE` vem dos patches `pae-vbe-probe`,
`pae-probe-cr3-debug`, `pae-framebuffer-map` e `pae-probe-serial`. O painel e
desenhado pelo kernel usando os dados VBE/framebuffer e pode permanecer visivel
se o boot parar antes do desktop; os campos `KERNEL`, `MEMORY`, `CR3`, `PTV` e
`KSP0` ajudam a localizar a ultima etapa executada. Portanto:

- a tela de sonda nao prova que o desktop iniciou;
- o painel nao e o monitor VBE de uma imagem de referencia e nao deve ser
  confundido com ele;
- builds novos exibem `MEMORY WAITING`, `MEMORY INIT` e `MEMORY READY`; logs de
  builds anteriores podem conter `VM WAITING` ou `PAE VM: st=`, que sao os
  rotulos antigos do servidor de memoria virtual;
- uma sonda parada em `MEMORY WAITING` indica que ainda nao foi reportado o
  estado posterior do servidor de memoria virtual; nao identifica, por si so,
  a causa;
- se a tela final desejada nao deve exibir esse painel, a instrumentacao deve
  ser desativada/removida numa imagem de producao, sem alterar a sequencia PAE.

## Configuracao do build

`minix/patches/apply-girotron-minix-patches.sh` aceita `GIROTRON_PAE=0|1`
(padrao `1`). Com `1`, aplica o nucleo PAE, as correcoes para memoria virtual,
memoria fisica/framebuffer e as extensoes do mapa de memoria. O build da imagem tambem
usa `GIROTRON_PAE=1` para marcar `pae` no manifesto da imagem; o manifesto nao
substitui verificacao do codigo ou teste runtime.

Para combinar os modulos PAE/AVX com o BOOT monitor da linhagem UIW, o wrapper
`Build-GiroTron-15b-Final-Image.sh` aceita
`GIROTRON_PRESERVE_BOOT_MONITOR=1` (bloco de opcoes antes da montagem do
manifesto). Esse seletor impede a substituicao do modulo `BOOT` pelo doador,
sem desligar a substituicao de kernel/servidor de memoria virtual/raiz. Deve
ser usado junto de uma
imagem de referencia explicita e de `GIROTRON_PRESERVE_BOOT_CONFIG=1`; o
manifesto deve confirmar que BOOT e BOOT.CFG continuam iguais a referencia.

O caminho de build deve partir de uma arvore MINIX consistente. O script recusa
a combinacao `GIROTRON_PAE=0` quando detecta a API `vm_map_phys64()` ja
integrada, para evitar uma falsa imagem "sem PAE" montada sobre fontes com
alteracoes PAE residuais.

## Fidelidade do teste QEMU

Para testes destinados ao HP EliteDesk 705 G1 com BIOS de 2014 e Radeon R7,
use o perfil padrao do runner
[`Run-GiroTron-QEMU-Image.py`](./_tools/Run-GiroTron-QEMU-Image.py):
`Opteron_G5` (CPU AMD aproximada), quatro CPUs, `q35`/ICH9 e `ati-vga`.
QEMU nao fornece o APU/Kaveri, o FCH AMD, a Radeon R7 nem o BIOS HP exatos;
essa configuracao e uma aproximacao, nao uma emulacao fiel em todos os
componentes. O acelerador TCG tambem pode nao implementar todas as extensoes
do modelo de CPU; preserve os avisos stderr. Nao use Haswell ou outra CPU Intel
como evidencia de validacao para esse alvo. Registre os modelos no resultado e
somente considere sucesso quando a interface aparecer; a linha VBE isolada nao
e suficiente. A regra persistente do projeto esta em [`AGENTS.md`](./AGENTS.md).
Todo boot visivel tem limite de seis minutos; sem a interface GiroTron, o
resultado e FAIL/invalido. Em caso de falha, inspecione registradores, pilha,
mensagens e dados de memoria via QMP. Para regressao SMP com PAE/AVX, leia os
estagios por CPU e a ordem de `fpu_init()`/XSAVE; desligar AVX serve somente
para isolar a causa, nao para aprovar a compilacao final.

### Candidata documentada nesta data

`girotron-15b-uiW-smp-final-4cpu-pae-avx-uiw-vbe.img` foi derivada da imagem
SMP UIW final, SHA-256 `25ef995bcd54fae004563f69dfdf1713ee5b24cc19f8bd03019540e70ca65f58`.
O manifesto informa `smp`, `pae` e `avx`; BOOT tem SHA-256
`c8eaa522d45dce908e99b457e4bfff5d475c99ee7dac43ef0ed41b912fb273d8` e
BOOT.CFG tem SHA-256
`4a7b7e0e233b89ea05730649800b8a8a9abf758b6273b40e0f84371a564d0b2f`, iguais
aos da imagem de referencia. O teste visivel iniciado para essa candidata
perdeu conexao QMP aos 43 segundos e nao produziu captura. Resultado
inconclusivo; nao e evidencia de boot completo nem de falha do VBE.

## Estado de validacao

Atualizado em 2026-12-06 15:39 -03:00.

A correcao de boot do servidor de memoria virtual esta versionada em
[`minix-3.3.0-pae-vm-ondemand-boot.patch`](./minix/patches/minix-3.3.0-pae-vm-ondemand-boot.patch):
`allocmem_prealloc_junk` continua usando `libexec_alloc_vm_prealloc`, pois
contem dados de arquivo que o loader precisa preencher; somente
`allocmem_prealloc_cleared` usa `libexec_alloc_vm_ondemand`. O hunk foi validado
com `patch --dry-run` e aplicado no build. O wrapper
[`Build-GiroTron-15b-Final-Image.sh`](./Build-GiroTron-15b-Final-Image.sh)
registra esse patch no manifesto pelo alias `PAE_VM_ONDEMAND_BOOT_PATCH`
(linha 129).

Foi construida, sem AVX, a candidata
`_tools/downloads/girotron-15b-hid-proof-pae-only-candidate-v2.img`, SHA-256
`2977826b8a6bc6e6a55215cce38d1d4484094dffad35c1a19732368d4fd493bb`. O
manifesto registra `smp` e `pae`, nao `avx`; confirma que BOOT.CFG corresponde
a base canonica e que mudaram somente `BOOT`, `KERNEL`, `MOD06_MEMORY` e
`MOD09_VM`. Isso comprova o conteudo montado, nao um boot PAE funcional.

Resultados visiveis, perfil `Opteron_G5`, 4 CPUs, Q35/ICH9, `ati-vga`, TCG
multithread, sempre com limite maximo de 360 segundos:

- Candidata v2 com rastreamento: FAIL em 345 s; sem desktop, QMP desconectou.
  O fim do rastreio mostra execucao em CPL3, `CR2=0`, `CR3=0x3fd81000` e
  `CR4=0x6b0` (PAE ativo), mas nao fornece a tela nem a causa da desconexao.
- Candidata v2 sem rastreamento pesado: FAIL; as capturas aos 150 e 270 s
  mostram tela preta depois do handoff do carregador; QEMU saiu com codigo 0
  aos 277 s.
- Imagem canonica intacta, sob o mesmo perfil: tambem FAIL; tela preta aos
  120 e 240 s e saida do QEMU com codigo 0 aos 287 s. Portanto o perfil
  `ati-vga`/VBE ou o caminho de boot em QEMU tambem precisa ser isolado antes
  de atribuir o resultado exclusivamente ao PAE.
- Diagnostico visivel da candidata com VGA padrao (`std`): handoff VBE
  capturado aos 20 s com `mode 0x17a`, `1280x800x32`, endereco fisico
  `0xfd000000`, `stride 5120`, RGB `8:16/8:8/8:0`; a imagem ficou preta aos
  50 e 80 s. Como a tela preta persistiu por mais de um minuto depois do
  handoff, o teste foi invalidado e QEMU foi fechado aos 111 s (codigo
  `4294967295` produzido pelo encerramento controlado). O rastreio final mostra
  CPL3 em `EIP=0x0805d413`, `CR2=0`, `CR3=0x3fd81000`, `CR4=0x6b0`; nao ha
  indicacao de page fault no trecho final. A conexao QMP adicional usada para
  `info mem`/`info tlb` expirou antes do greeting, entao estes dados nao foram
  obtidos por QMP.
- Diagnostico da imagem canonica com VGA padrao: tambem sem desktop; a captura
  aos 120 s mostra a mesma sonda VBE e o runner invalidou a execucao apos perda
  QMP aos 171 s. Nao foi usada como validacao do perfil ATI.

## Continuacao da investigacao SIGSEGV — 2026-12-07

Base canonica confirmada: `girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img`,
SHA-256 `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`.
As candidatas abaixo foram construidas com `GIROTRON_SMP=1`,
`GIROTRON_PAE=1`, `GIROTRON_AVX=0`, mantendo o BOOT/BOOT.CFG da linhagem
canonica.

- v20, SHA-256 `647aae39b4a599b6932c2521e726c8aeffc6e62a958a5bcea3287aeeee6cac85`:
  FAIL em 338 s, sem desktop; `/etc/rc` recebeu sinal 11. `CR4=0x6b0`
  confirma PAE ativo. O `CR2=0x0809b2bc` final e o `EIP=halt_cpu` sao
  estados finais e nao identificam a origem do sinal.
- v21, SHA-256 `61c9beed510a603060bd5c77203458b650d02b38f88f9aa604d8685f8a15e2f9`:
  FAIL em 337 s, sem desktop, captura final preta e o mesmo sinal 11 em
  `/etc/rc`. A sonda para excecoes nao-page-fault foi compilada no kernel,
  mas nao apareceu no dump recolhido. A tentativa de ler 8192 bytes com o
  comando adicional `xp/8192cb` falhou por sintaxe HMP; portanto nao deve ser
  interpretada como dump ampliado valido.
- v22, SHA-256 `277267565180bee1b0a0bb855846410da5754fbeb261fab497ff506208c78dfc`:
  FAIL em 333 s, sem desktop e tela preta. A revisao do patch encontrou a
  mensagem da sonda de origem dentro de um comentario em `system.c`; ela nao
  foi compilada. Portanto v22 nao fornece evidencias sobre a origem do sinal,
  e a instrumentacao foi corrigida antes de iniciar nova candidata. A tentativa
  de anexar manualmente `xp/3036cb 0x433d00` ao runner tambem foi malformada
  (o runner registrou `xp/3036cb` sem o endereco); o dump interno padrao do
  runner permaneceu disponivel.

Evidencias v20/v21 em `_tools/test-results/`:
`girotron-pae-v20-visible-ohci-segv-context-20261207.results.txt`,
`girotron-pae-v20-visible-ohci-segv-context-20261207.serial.log.qmp-diagnostic.txt`,
`girotron-pae-v21-visible-ohci-20261207.results.txt`,
`girotron-pae-v21-visible-ohci-20261207.serial.log.qmp-diagnostic.txt` e
`girotron-pae-v22-visible-ohci-20261207.results.txt` e
`girotron-pae-v22-visible-ohci-20261207.serial.log.qmp-diagnostic.txt`.
Ambos os boots usaram o runner oficial, SDL visivel, Q35/ICH9 aproximado,
SeaBIOS, Opteron_G5 sem AVX, quatro CPUs, 1 GiB, ATI generica, OHCI e TCG
multithread. Nenhum foi aprovado.

O diagnostico ainda nao identifica a correcao funcional: os marcadores de
SIGSEGV do servidor de memoria virtual nao estao no dump e a instrumentacao
de excecao nao reportou a origem. Para fechar essa lacuna, foi acrescentada
`minix-3.3.0-pae-signal-source-diag.patch`, que regista origem/alvo no caminho
comum `cause_sig()`. A primeira candidata que incluiu a sonda tinha o hunk
no contexto errado; v22 foi declarada FAIL e a sonda foi reposicionada depois
de `/* Lookup signal manager. */`. O runner continuara a usar seu dump QMP
interno padrao; comandos HMP adicionais so devem ser incluídos quando sua
chamada e saida forem validadas. O resultado do desktop continua sendo o
criterio de aprovacao.

A sonda textual vem do codigo do carregador em
[`vbe.c:223`](./sys/arch/i386/stand/lib/vbe.c:223) e a selecao do modo e
impressa em [`vbe.c:540`](./sys/arch/i386/stand/lib/vbe.c:540). As execucoes
sem PAE e com PAE ficaram pretas no QEMU; portanto o VBE/QEMU continua sendo
uma variavel comum, e o teste ainda nao localiza sozinho uma falha exclusiva
do PAE.

Capturas do teste da candidata: [`tela aos 150 s`](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-visible-6min-no-trace-screen-150s.png)
e [`tela aos 270 s`](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-visible-6min-no-trace-screen-270s.png).
Capturas da referencia: [`tela aos 120 s`](./_tools/test-results/girotron-15b-hid-proof-base-visible-6min-screen-120s.png)
e [`tela aos 240 s`](./_tools/test-results/girotron-15b-hid-proof-base-visible-6min-screen-240s.png).
O diagnostico VGA padrao da candidata esta em
[`20 s`](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-vga-std-screen-20s.png),
[`50 s`](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-vga-std-screen-50s.png)
e [`80 s`](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-vga-std-screen-80s.png);
a captura de referencia e
[`120 s`](./_tools/test-results/girotron-15b-hid-proof-base-vga-std-diagnostic-screen-120s.png).

Nenhuma imagem candidata foi promovida e a imagem canonica nao foi alterada.
PAE ainda nao esta aprovado; AVX nao deve ser habilitado ou testado ate o PAE
chegar a interface GiroTron numa execucao visivel valida. O teste nao prova uso
de RAM acima de 4 GiB. Consulte [limites.md](./limites.md) antes de afirmar
validacao.

## Fontes canonicas

- [Patch principal PAE](./minix/patches/minix-3.3.0-pae-i386.patch)
- [Servidor de memoria virtual e paginas fisicas dispersas](./minix/patches/minix-3.3.0-pae-vm-scattered-phys.patch)
- [Overflow de fim de regiao](./minix/patches/minix-3.3.0-pae-vm-region-end.patch)
- [Framebuffer PAE](./minix/patches/minix-3.3.0-pae-framebuffer-map.patch)
- [Aplicacao/ordem dos patches](./minix/patches/apply-girotron-minix-patches.sh)
- [API fisica de 64 bits do driver de memoria](./minix/patches/minix-3.3.0-pae-memory-map.patch)
- [Endereco fisico largo no DDEKit](./minix/patches/minix-3.3.0-ddekit-pae-phys.patch)

## Estado para retomada — 2026-12-06 17:20 -03:00

A unica base permitida continua sendo a imagem cujo SHA-256 e
`5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`. O nome
esperado `girotron-15b-hid-proof-ohci-interrupt-idle-v1.img` nao estava presente
na ultima verificacao; `girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img`
estava presente com o mesmo SHA-256. Antes do proximo build, passe esse caminho
por `GIROTRON_REFERENCE_IMAGE` e valide o hash. O inventario detalhado de modulos,
proveniencia e tentativas esta em
[`inventario-base-hid-proof.md`](./inventario-base-hid-proof.md), secao
"Retomada da linhagem PAE-only".

A candidata v7, baseada na imagem de hash canonico, tem SHA-256
`b5e139010bb1a06db5bc6ba859a1b2b6402c8505e8e64d005486f0183d80ebc2`; o
manifesto registra `smp` + `pae`, sem `avx`, e confirma `BOOT` e `BOOT.CFG`
inalterados. O modulo `MOD02_RS` agora e o binario recompilado
`/root/minix-src/obj/destdir.girotron/service/rs` (SHA-256
`2667c6d8a203451c9df619e6971fd3f723f9f7db7ca76e8c3d45ee9d2d098c8a`). A
v5 nao tinha atualizado RS; a v6 atualizou RS, mas substituiu BOOT e nao foi
validada; usar v7, nao v5/v6, como candidata de diagnostico.

O teste visivel v7 com VGA padrao, Q35, `Opteron_G5`, TCG, 1 CPU e 1.024 MiB
ficou preto por mais de 60 s apos o handoff VBE e nao mostrou a interface. Foi
invalidado e fechado aos 171 s (limite configurado: 360 s). QMP mostra
`CR4=0x6b0` (PAE ativo), `CR3=0x094bd000`, `EIP=0xf043e740`,
`CR2=0xefbfe014` e mensagens ate `PAE VM: st=9 err=0` (rotulo antigo de
`MEMORY READY`). A CPU
permaneceu em `inb`. A segunda sondagem perdeu QMP aos 142 s; o registro atual
nao comprova qual falha ocorre depois do estado READY da memoria virtual. A
divergencia das tabelas RS foi observada na v4, mas ainda nao se pode afirmar
que seja a falha da v7.

## Registro terminologico

Em 2026-12-06 22:20 -03:00, os textos explicativos e os rotulos da sonda foram
esclarecidos para usar “memoria virtual”/“MEMORY” no lugar do ambiguo “VM”.
Nomes tecnicos internos do MINIX e nomes de patches foram preservados.
O codigo de diagnostico alterado esta em
`minix/patches/minix-3.3.0-pae-vbe-probe.patch` (rotulos do painel e estados)
e `minix/patches/minix-3.3.0-pae-probe-serial.patch` (prefixo serial); a
validacao do prefixo esta em
`minix/patches/apply-girotron-minix-patches.sh`.

Resultados salvos:

- [Resultado principal v7](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v7-vga-std-1cpu-6min.results.txt)
- [Amostras QMP/stack/memoria v7](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v7-vga-std-1cpu-diagnostic.qmp-samples.txt)
- [Captura da tela v7](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v7-live.ppm)
- [Manifesto da candidata v7](./_tools/downloads/girotron-15b-hid-proof-pae-only-candidate-v7.img.modules.json)

As mudancas do empacotamento RS feitas nesta sessao estao em
[`Build-GiroTron-15b-Final-Image.sh`](./Build-GiroTron-15b-Final-Image.sh),
linhas 127-128, e
[`replace_girotron_ramroot.py`](./_tools/replace_girotron_ramroot.py),
linhas 436, 477-483, 619-623 e 775-780. O build v7 e a sintaxe passaram; o
teste de boot falhou. Nenhuma candidata foi aprovada ou promovida, a base nao
foi modificada, e AVX deve continuar desligado ate PAE alcancar a interface
num teste visivel aprovado.

## Retomada — ACL PCI do framebuffer PAE (2026-12-06 21:47 -03:00)

A causa imediata de a candidata v13 permanecer identica a v12 foi confirmada:
o patch `minix-3.3.0-pae-fb-pci-acl.patch` alterava
`/root/minix-src/etc/system.conf`, mas a imagem era montada usando a copia
antiga em `obj/destdir.girotron/etc/system.conf`. O script
[`Build-GiroTron-RAMRoot-Image.sh`](./Build-GiroTron-RAMRoot-Image.sh), linhas
118-134, agora aplica idempotentemente o mesmo patch ao `DESTDIR` quando
`GIROTRON_PAE=1`, antes de copiar a arvore para o root filesystem. O patch de
origem concede IPC `pci` ao servico `fb` e acesso PCI apenas as classes VGA
`3/0` e legada `0/1`.

A candidata v14 foi construida diretamente da referencia canonica
`girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img` (SHA-256
`5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`):

- Arquivo: `girotron-15b-hid-proof-pae-only-candidate-v14-fb-pci-acl-staged.img`
- SHA-256: `44b46194b6d698c305ae4bdeecf1ce1600d4aee703dd780e5fbb4eebff74f4c0`
- Recursos: `smp`, `pae`; AVX permanece desligado.
- `BOOT.CFG`: 2.044 bytes, SHA-256
  `1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd`;
  manifesto confirma igualdade com a base e com a configuracao-fonte.
- `MOD06_MEMORY` mudou de `1d1c7ee2824edec2852f5c5a9048b3f18b445efd07d8515f2ab3b914d2004525`
  em v13 para `7d4c4fecc7ef633c3aca0686ae046d232ff11140689f0e00a77b0955f2fe1600`
  em v14, consistente com a alteracao do root filesystem empacotado.
- v13 tinha SHA-256 `1a3e03fa04eaa864a80515fe650a14f43a442d5c6df1c6ee4475936966015b6c`;
  v12 e v13 tinham o mesmo hash. A v14 difere e o manifesto confirma a mesma
  imagem-base canonica, sem substituir `BOOT.CFG`.

O build terminou com codigo 0; `sh -n` passou e `patch --dry-run` confirmou
que o hunk pode ser aplicado ao `DESTDIR`. A compilacao da v14 registrou a
politica PCI no `DESTDIR` (linhas 581-586). **A v14 ainda nao foi testada no
QEMU visivel e nao e aprovada**: nao havia janela QEMU aberta e o runner visual
nao foi iniciado. Portanto, nao afirmar que o framebuffer ou o desktop
funcionam; manter AVX desligado e nao promover a candidata ate concluir a
execucao visivel de ate 360 segundos.

## Retomada — ABI do init e candidata v15 PAE (2026-12-07 07:44:06 -03:00)

Para investigar a ausencia do desktop na v14, o init foi recompilado contra a
ABI de syscalls PAE e empacotado como `MOD11_INIT`. Esta e uma hipotese de
diagnostico; a recompilacao ainda nao demonstra que ela corrige o boot.

Rastreio das alteracoes de codigo:

- [`Build-GiroTron-RAMRoot-Image.sh`](./Build-GiroTron-RAMRoot-Image.sh),
  linhas 343-355: no build PAE recompila `sbin/init`, instala-o no DESTDIR e
  guarda a copia em `girotron-pae-init`.
- [`Build-GiroTron-15b-Final-Image.sh`](./Build-GiroTron-15b-Final-Image.sh),
  linhas 131 e 136: fornece essa copia como `MOD11_INIT` e registra sua origem
  no manifesto.
- [`minix-3.3.0-pae-probe-serial.patch`](./minix/patches/minix-3.3.0-pae-probe-serial.patch),
  linha 17: usa o rotulo serial `PAE VM`, consistente com a arvore MINIX usada
  neste build.
- [`apply-girotron-minix-patches.sh`](./minix/patches/apply-girotron-minix-patches.sh),
  linhas 1074-1080: reconhece a sonda ja aplicada, incluindo o rotulo atual
  `PAE K: VM CR3`. A primeira tentativa de build falhou porque os marcadores
  ainda esperavam `PAE MEMORY` e `PAE K: MEM CR3`; depois de alinhar os
  marcadores, o build completou. Nenhuma alteracao manual foi feita na arvore
  `/root/minix-src` para contornar o conflito.

A candidata foi construida da referencia canonica
`girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img`, SHA-256
`5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`:

- Arquivo: `girotron-15b-hid-proof-pae-only-candidate-v15-init-abi-rebuild.img`
- SHA-256: `96028520353ab4e0fb644d0fbcdd753301072238203f52e1f9496007db3e467c`
- Recursos no manifesto: `smp`, `pae`; `avx` ausente.
- `MOD11_INIT` recompilado: SHA-256
  `a7b25ceec346b7db069577916d4657fdac9f439514d44f395e2220934cd98f16`.
- `BOOT.CFG` preservado: 2.044 bytes, SHA-256
  `1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd`,
  igual ao da referencia.
- Resultado do build: codigo 0. O log detalhado esta em
  [`girotron-pae-v15-init-abi-build-retry2-20261207.log`](./_tools/test-results/girotron-pae-v15-init-abi-build-retry2-20261207.log)
  e o manifesto em
  [`girotron-15b-hid-proof-pae-only-candidate-v15-init-abi-rebuild.img.modules.json`](./_tools/downloads/girotron-15b-hid-proof-pae-only-candidate-v15-init-abi-rebuild.img.modules.json).

**Validacao QEMU pendente, imagem nao aprovada.** A pedido do usuario, o teste
visivel foi adiado antes da inicializacao do QEMU; nao foram criados logs ou
capturas de teste para a v15. Nao concluir que o desktop funciona. Ao retomar,
usar janela visivel com `Opteron_G5`, 4 CPUs, Q35/ICH9, ATI VGA, 1.024 MiB,
OHCI, TCG multithread e limite de 360 segundos. AVX deve continuar desligado.

## Evidencias v14 e preparacao do teste visivel (2026-12-07 07:56:19 -03:00)

Leitura dos resultados locais anteriores:

- `girotron-pae-v14-kmessages-fullring-20261207.results.txt` registra tela
  preta aos 91 segundos. Contudo, `boot_menu_keys_sent` esta vazio: o runner
  nao selecionou a entrada OHCI do menu MINIX. A corrida nao e um teste
  conclusivo da inicializacao PAE. O controle canonico de 62 segundos tambem
  nao enviou teclas ao menu.
- O dump de memoria QMP de `girotron-pae-v14-kmessages-fullring-20261207`
  preservou as sondas `PAE VM`, a descompressao do imgrd e
  `VFS: initial imgrd mount returned 0`. O ultimo marcador de progresso
  encontrado e `GIROTRON: init IPC exit #36 call=3 result=0`.
- No instante da captura, CPU0 tinha `EIP=f0439652`, resolvido para
  `halt_cpu` no ELF do kernel em `/root/minix-src/obj/minix/kernel/kernel`;
  `HLT=1`, `CR2=080a4ffc`, `CR3=3fd82000` e `CR4=000006b0`. O bit PAE de CR4
  esta ativo. `halt_cpu` pode ser o idle normal; estes dados, sem os PCs/estados
  das outras CPUs e sem uma entrada de menu selecionada, nao bastam para
  chamar o estado de congelamento nem atribuir a causa a um modulo.
- `query-cpus-fast` confirma quatro vCPUs presentes; `query-cpus` nao e um
  comando QMP valido nesta versao. A proxima coleta deve usar o HMP `info
  cpus`, alem de `info registers`, `info irq`, `info pci` e amostras periodicas
  do intervalo fisico `xp/10008cb 0x433d00`.

O WSL distro `GiroTronUbuntu2204` e o checkout `/root/minix-src` estao
disponiveis. O QEMU Windows 11.1.0 pode ser invocado pelo WSL e abrir a janela
SDL. A candidata v15 ainda nao foi iniciada: a janela de terminal aberta
registrou entrada fisica repetidamente, e o usuario escolheu **later** para
liberar o terminal. Retomar somente quando o terminal WSL estiver ocioso; nao
contornar a protecao de interacao.

Comando planejado para essa retomada: iniciar a candidata v15 pelo runner a
partir do terminal WSL, com `--display sdl`, `--usb-controller ohci`,
`--auto-select-boot-hcd`, `--max-seconds 360`, `--post-desktop-seconds 0`,
`--debugcon` e amostras QMP a cada 10 segundos. Aprovar somente se a interface
GiroTron ficar visivel; se houver handoff VBE e a tela continuar preta por mais
de 60 segundos, invalidar e usar as amostras para localizar a etapa parada.

## Resultado v15 e rastreamento do runcom (2026-12-07 08:10:40 -03:00)

O teste visivel da candidata v15 foi concluido com a entrada OHCI selecionada
(`boot_menu_keys_sent=3,enter`). A janela ficou preta durante os 366 segundos
registrados; nenhum marcador de desktop ou handoff VBE apareceu. O QEMU ainda
estava em execucao ao final, portanto a imagem **falhou** e nao foi aprovada.
A execucao usou a aproximacao QEMU Q35/ICH9, SeaBIOS, `Opteron_G5`, quatro
vCPUs, 1.024 MiB, ATI VGA, OHCI e `tcg,thread=multi`; isso nao reproduz o BIOS
HP nem a Radeon R7 reais.

- Resultado:
  [`girotron-pae-v15-visible-ohci-monitor-20261207.results.txt`](./_tools/test-results/girotron-pae-v15-visible-ohci-monitor-20261207.results.txt)
- Serial:
  [`girotron-pae-v15-visible-ohci-monitor-20261207.serial.log`](./_tools/test-results/girotron-pae-v15-visible-ohci-monitor-20261207.serial.log)
  terminou em `init: entering runcom`, sem `init: executing /etc/rc`.
- Amostras QMP:
  [`girotron-pae-v15-visible-ohci-monitor-20261207.qmp-samples.txt`](./_tools/test-results/girotron-pae-v15-visible-ohci-monitor-20261207.qmp-samples.txt).
  CR4 continha PAE (`0x6b0`); CPU0 repetiu `halt_cpu` com `HLT=1`, mas IRQ0
  continuou aumentando. Isso nao prova congelamento global nem identifica a
  chamada que bloqueou.
- Captura:
  [`girotron-pae-v15-visible-ohci-monitor-20261207.png`](./_tools/test-results/girotron-pae-v15-visible-ohci-monitor-20261207.png),
  tela preta.

Foi preparada instrumentacao incremental para separar `fork`, `setsid`,
atraso DTR, abertura do console e `login_tty`; ela e diagnostica, nao uma
correcao presumida:

- [`minix-3.3.0-girotron-init-runcom-trace.patch`](./minix/patches/minix-3.3.0-girotron-init-runcom-trace.patch),
  linhas 1-58: adiciona marcadores serializados ao caminho `runetcrc()` e
  `setctty()`.
- [`apply-girotron-minix-patches.sh`](./minix/patches/apply-girotron-minix-patches.sh),
  linha 1788: detecta a aplicacao completa dos marcadores; linha 2201:
  aplica o patch depois da instrumentacao-base do init.
- [`Build-GiroTron-15b-Final-Image.sh`](./Build-GiroTron-15b-Final-Image.sh),
  linha 137: registra o patch no manifesto da imagem PAE com alias proprio.

`sh -n` passou para os scripts de aplicacao/build e `git apply --check`
confirmou o patch na arvore `/root/minix-src`. Proxima candidata: preservar a
referencia canonica e seu `BOOT.CFG`, criar uma imagem v16 separada, manter PAE
e SMP ativos e AVX desligado, entao repetir o boot QEMU visivel por no maximo
360 segundos com selecao OHCI. **Build e reteste v16 ainda pendentes neste
registro.**

## Bloqueio ao iniciar a v16 (2026-12-07 08:14:43 -03:00)

Foi feita a verificacao de foco solicitada, aguardando tres segundos e
confirmando que a janela mintty estava focada. Ainda assim, as tentativas de
interagir com o terminal foram interrompidas por entrada ativa do usuario.
Verificacoes somente de leitura confirmaram que o arquivo de log de build e a
imagem v16 nao foram criados; portanto, nenhum build ou teste v16 foi iniciado.
Retomar quando o terminal aceitar entrada, usando o patch de rastreamento ja
validado e preservando a referencia e a imagem v15.
## Investigacao e correcao do bloqueio PCI/ACPI na v52 (2026-12-07 22:50 -03:00)

Reproducao e causa raiz do sintoma "a interface nao aparece" da candidata
`girotron-pae-v52-service-error-trace.img`:

- O `debugcon` da v52 parava, ao publicar o `fb`, logo apos `publish_mapdriver`
  (sem `publish_pci_set_acl`). Extraindo da RAM do guest (QMP `pmemsave`) o
  `/var/run/girotron-pci-init.log`, confirmou-se que o **servico PCI ficava preso
  em `record_irq` -> `acpi_get_irq`** (ultima linha `acpi_get_irq_begin=0`), sem
  chegar a `init_complete=0`. Como o `pci_set_acl(fb)` do RS espera por esse
  servico, o **RS bloqueava** e todo o arranque parava. Evidencia guardada em
  `_tools/test-results/girotron-pae-v52-cline-pci-init-log-evidence.txt`.

- Correcoes aplicadas (patches novos, idempotentes, registados em
  `minix/patches/apply-girotron-minix-patches.sh`):
  - `minix-3.3.0-pae-acpi-ready-notify.patch`: o servico ACPI publica
    `/var/run/girotron-acpi-ready` no inicio do laco de recepcao (usa
    `open`/`close` do libminc, sem stdio) e ignora notificacoes.
  - `minix-3.3.0-pae-pci-acpi-scan-tolerant.patch`: o varrimento PCI so fala com
    o ACPI depois de `girotron-acpi-ready` existir; caso contrario devolve `-1` e
    usa `derive_irq` (o IRQ do ACPI ja era best-effort).
  - `minix/releasetools/girotron_x86.rc`: `start_pci_service` espera (com prazo)
    por `girotron-acpi-ready` antes de arrancar o PCI; o `probe_terminal` usa um
    comando externo com prazo (o timing desse passo tambem acerta a ordem
    ACPI/PCI).

- Resultado (QEMU Windows 11.1.0, `-cpu Opteron_G5,-avx`, OHCI, q35, 4 vCPU,
  1 GiB; a configuracao que antes encravava sempre): a imagem corrigida
  `girotron-pae-v55-cline-fixes.img` (SHA-256
  `816c22ff808c98b3b658de4142ffae18317f9b4385ec076ef78ae8c69b86578d`)
  **desenhou a interface** e passou o teste visivel de 60 s em 2 de 3 execucoes
  (`visible_boot_test=true`, `publish_pci_set_acl=0`). Antes destas correcoes a
  mesma configuracao falhava sempre (0/2). Evidencia em
  `_tools/test-results/girotron-pae-v55-*` e `...cline-repro-*`.

- Limitacao em aberto: o arranque continua **intermitente** (1 de 3 execucoes
  falhou; os modos de falha variam entre encrave no `fb` e
  `publish_pci_set_acl=-208`). A fragilidade e de IPC/ordem em MINIX
  (PCI<->ACPI<->RS) e nao ficou deterministica. O eco da serial permanece gated
  (so `boot.log`): liga-lo expoe um defeito do `run_with_timeout` (devolve 127
  para comandos rapidos que terminam antes do `wait`, fazendo o arranque de
  servicos reportar "indisponivel"). Corrigir esse `run_with_timeout` e o
  proximo passo seguro para tornar o diagnostico visivel sem quebrar o arranque.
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