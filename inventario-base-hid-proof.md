# Inventário canônico da imagem HID-proof OHCI interrupt idle

Atualizado em 2026-12-06 21:47 -03:00. Esta é a única imagem autorizada como
base para futuras modificações da linha GiroTron 15b. Não substituir esta
referência nem reconstruir seu `BOOT.CFG` a partir de uma variante v13, v4,
R46 ou imagem doadora.

## Identidade imutável

| Campo | Valor verificado |
|---|---|
| Arquivo | `_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img` |
| Tamanho | 295.698.432 bytes |
| SHA-256 | `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9` |
| Manifesto | [`girotron-15b-hid-proof-ohci-interrupt-idle-v1.img.modules.json`](./_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img.modules.json) |
| Manifesto: estágio/recursos | `SMP`; `smp` |
| BOOT.CFG | 2.044 bytes; SHA-256 `1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd` |
| `integrated_sources` | Dois fontes registrados com alias e SHA-256 |

O nome do arquivo não significa que PAE ou AVX estejam ativos: o manifesto
registra apenas SMP. A configuração QEMU usada nesta sessão especificou quatro
CPUs, mas o serial do guest ficou vazio e o relatório automatizado não detectou
os marcadores de boot; isso não comprova os recursos reportados pelo guest.

## Módulos da imagem

Os tamanhos, extensões e hashes abaixo são os registrados no manifesto da
imagem. A extensão é o LBA ISO informado pelo manifesto.

| Módulo | LBA | Tamanho (bytes) | SHA-256 |
|---|---:|---:|---|
| `BOOT` | 53622 | 97668 | `c8eaa522d45dce908e99b457e4bfff5d475c99ee7dac43ef0ed41b912fb273d8` |
| `KERNEL` | 72 | 215320 | `01b6a9a6fbc285159fe9ca49de8e45975c5702def3f9499bb507dac5e1669615` |
| `MOD01_DS` | 192 | 76373 | `9397cf9f92cbad21ec84c55ba196b39b57c7a7cc2226b6771f72fb5dbc857245` |
| `MOD02_RS` | 230 | 104743 | `1f5d58f3f6d8904a11bf3d35313535ae2e1abb1633c6ff2cbd74d56affa75db7` |
| `MOD03_PM` | 282 | 86664 | `ff017a60833d434608256615475aae7dfe1b8b6789dbce7f80bc66626d8f0205` |
| `MOD04_SCHED` | 325 | 43985 | `369e176cc9e85de094416cb85dd3edc45f7a6443cf60b512b858f77600c00243` |
| `MOD05_VFS` | 347 | 190895 | `1de61d662b457d5ff365e3e11af7cff0c577c16a8a8c7091de17a2357e612c9c` |
| `MOD06_MEMORY` | 53670 | 85056328 | `6d86e5fbf97551a2d765dbee2699081779e4237722e559880bea863acefdd2da` |
| `MOD07_TTY` | 53093 | 90818 | `db4e23ffdd8aec0bb4f37807f56585df1e89c9ec899ffc16dd06e450f137a714` |
| `MOD08_MFS` | 53138 | 124357 | `9c0c41246795e109d73a04149dfd32f9cb6728e49ddffda215e35331927e755d` |
| `MOD09_VM` | 53199 | 125200 | `d40d3276feedd6771ad8f3887997c8b67f7f5ff0668389175fcc9991910f0678` |
| `MOD10_PFS` | 53270 | 315553 | `dc43e9f0b6e3f8441e53a44670f9a750e63b80c26015818452e0e5705d22d9a6` |
| `MOD11_INIT` | 53425 | 395473 | `e87c5a0a101357d2859bd2a3506e0ecdc086025b8d266db1c101e7f66d63f50e` |

## Linhagem e proveniência da derivação

O manifesto declara como imagem-pai
[`girotron-15b-uiW-smp-final-4cpu-ohci-yield-poll-hid-proof-4cpu.img`](./_tools/downloads/girotron-15b-uiW-smp-final-4cpu-ohci-yield-poll-hid-proof-4cpu.img),
SHA-256 `b0b855107e553804a3d440d7168aeed40b4ff8a9c48047c782d8a3dffa7f8e37`.
Comparado com essa imagem-pai, mudaram `KERNEL`, `MOD06_MEMORY` e `MOD09_VM`;
`BOOT` e os outros dez módulos são idênticos segundo os hashes dos manifestos.
O `BOOT.CFG` corresponde byte a byte à imagem-pai e a imagem contém SMP, sem
PAE/AVX habilitados no manifesto.

O manifesto registra os fontes integrados que compõem a correção de URBs
interrupt:

| Alias | Fonte | SHA-256 |
|---|---|---|
| `HID_INTERRUPT_NAK_OHCI` | [`ohci.c`](./minix/drivers/usb/usbd/hcd/ohci/ohci.c) | `b20c3a5a801b3c635ba2fa37761393d71c6837b41fd7111992f5ecf58b8076c7` |
| `HID_INTERRUPT_NAK_HCD_CORE` | [`hcd.c`](./minix/drivers/usb/usbd/hcd/hcd.c) | `2ed95b7017d108469ecc6d83911ed53f0765c753c109cad38d61e747fab2eb19` |

Esses hashes identificam os fontes usados na derivação, não são hashes dos
patches históricos nem uma prova de que cada módulo alterado contém apenas
essas mudanças.

## Patches e modificações: evidência e limites

O registro de build relacionado
[`girotron-15b-ohci-qmp-hid-4cpu.build.log`](./_tools/test-results/girotron-15b-ohci-qmp-hid-4cpu.build.log)
contém 127 linhas `Already applied` para a árvore de fontes usada naquele
build OHCI/QMP/HID. É evidência de patches aplicados nessa árvore relacionada,
mas não contém hash da imagem-pai nem prova criptográfica de que cada patch da
lista abaixo gerou os módulos desta derivação. Preserve essa distinção ao usá-la:

```text
minix-3.3.0-girotron-smp-max-cpus.patch
minix-3.3.0-smp-acpi-init-order.patch
minix-3.3.0-smp-acpi-split-init.patch
minix-3.3.0-smp-ap-idt-copy.patch
minix-3.3.0-smp-percpu-entry-msr.patch
minix-3.3.0-smp-ap-startup-tsc-timeout.patch
minix-3.3.0-smp-ap-startup-poll-bound.patch
minix-3.3.0-smp-ap-startup-no-tsc.patch
minix-3.3.0-smp-entry-stack-sync.patch
minix-3.3.0-smp-ap-boot-stages.patch
minix-3.3.0-smp-enable-apic-default.patch
minix-3.3.0-smp-init-sipi-protocol.patch
minix-3.3.0-smp-target-init-deassert.patch
minix-3.3.0-sys-ai.patch
minix-3.3.0-sys-ai-windows.patch
minix-3.3.0-sys-ai-vm-config.patch
minix-3.3.0-sys-ai-self-migration.patch
minix-3.3.0-sys-ai-self-migration-trace.patch
minix-3.3.0-sys-ai-self-migration-preempt.patch
minix-3.3.0-sys-ai-fpu-migration.patch
minix-3.3.0-sys-ai-single-wakeup.patch
minix-3.3.0-sys-ai-deferred-handoff.patch
minix-3.3.0-sys-ai-service.patch
minix-3.3.0-pm-exit-trace.patch
minix-3.3.0-pm-exit-trace-diagctl.patch
minix-3.3.0-girotron.patch
minix-3.3.0-girotron-raw-headers.patch
minix-3.3.0-girotron-vbe-handoff.patch
minix-3.3.0-vbe-rgb565.patch
minix-3.3.0-girotron-vbe-deferred.patch
minix-3.3.0-girotron-branding.patch
minix-3.3.0-girotron-desktop-ready.patch
minix-3.3.0-pckbd-mouse-enable.patch
minix-3.3.0-pckbd-io-error-guards.patch
minix-3.3.0-pci-sys-getmachine-diagnostic.patch
minix-3.3.0-pci-sys-getmachine-error-propagation.patch
minix-3.3.0-pci-init-stage-trace.patch
minix-3.3.0-pci-init-progress-trace.patch
minix-3.3.0-pci-acpi-endpoint-trace.patch
minix-3.3.0-pci-init-trace-libc.patch
minix-3.3.0-pci-acl-error-propagation.patch
minix-3.3.0-usbd-root-ports.patch
minix-3.3.0-usbd-event-guard.patch
minix-3.3.0-usbd-scheduler-init-order.patch
minix-3.3.0-usbd-i386.patch
minix-3.3.0-usbd-i386-config.patch
minix-3.3.0-usbd-startup-trace.patch
minix-3.3.0-usbd-post-hcd-trace.patch
minix-3.3.0-usbd-active-trace.patch
minix-3.3.0-usbd-xhci-port-trace.patch
minix-3.3.0-usbd-xhci-register-order.patch
minix-3.3.0-usbd-xhci-enum-trace.patch
minix-3.3.0-usbd-enumeration-progress-trace-v2.patch
minix-3.3.0-usbd-set-address-trace.patch
minix-3.3.0-usbd-control-wait-trace.patch
minix-3.3.0-usbd-xhci-endpoint-direct-dispatch.patch
minix-3.3.0-usbd-xhci-bulk-trace.patch
minix-3.3.0-usb-storage-diagnostic-output.patch
minix-3.3.0-usb-storage-endpoint-trace.patch
minix-3.3.0-usb-storage-parser-diagnostic-trace.patch
minix-3.3.0-usb-storage-config-length.patch
minix-3.3.0-usb-storage-capacity.patch
minix-3.3.0-usb-storage-safecopy-trace.patch
minix-3.3.0-usb-storage-block-transfer-trace.patch
minix-3.3.0-usb-storage-callback-rate-limit.patch
minix-3.3.0-usb-storage-read-progress-trace.patch
minix-3.3.0-usb-storage-read-stage-trace.patch
minix-3.3.0-usb-storage-multi-device.patch
minix-3.3.0-usb-console-trace-noop.patch
minix-3.3.0-usbd-enable-serial-trace.patch
minix-3.3.0-usbd-trace-stdio.patch
minix-3.3.0-usb-register-ep-perm-trace.patch
minix-3.3.0-usb-async-driver-announce.patch
minix-3.3.0-ddekit-usb-queue-before-init.patch
minix-3.3.0-ddekit-usb-input-queue-range.patch
minix-3.3.0-ddekit-usb-device-connect-serialization.patch
minix-3.3.0-usb-dispatch-trace.patch
minix-3.3.0-usb-hid-dispatch-fix.patch
minix-3.3.0-devmand-usb-driver-start-check.patch
minix-3.3.0-devmand-async-driver-start.patch
minix-3.3.0-devmand-dispatch-trace.patch
minix-3.3.0-devmand-match-specificity.patch
minix-3.3.0-xhci-multi-device.patch
minix-3.3.0-xhci-phase0-guard.patch
minix-3.3.0-xhci-transfer-event-trace.patch
minix-3.3.0-xhci-event-lock.patch
minix-3.3.0-xhci-pci-deinit-prototype.patch
minix-3.3.0-hcd-interrupt-interval.patch
minix-3.3.0-xhci-interrupt-interval.patch
minix-3.3.0-usb-storage-mfs-ipc.patch
minix-3.3.0-mfs-block-safecopy-trace.patch
minix-3.3.0-mfs-block-safecopy-serial-trace.patch
minix-3.3.0-mfs-bdev-request-trace.patch
minix-3.3.0-mfs-trace-no-vfs-reentry.patch
minix-3.3.0-mfs-vfs-grant-error-context.patch
minix-3.3.0-mfs-vfs-request-trace.patch
minix-3.3.0-imgrd-visible-iovec-diagnostic.patch
minix-3.3.0-imgrd-all-requests-console.patch
minix-3.3.0-imgrd-iovec-einval-fallback.patch
minix-3.3.0-ddekit-pci-i386.patch
minix-3.3.0-i386-generated-kernel-headers.patch
minix-3.3.0-usb-hub-port-cap.patch
minix-3.3.0-usb-root-boot.patch
minix-3.3.0-girotron-ramroot.patch
minix-3.3.0-girotron-ramdisk-storage-deferred.patch
minix-3.3.0-girotron-ramdisk-acpi-required.patch
minix-3.3.0-girotron-ramdisk-input-deferred.patch
minix-3.3.0-girotron-ramroot-compress.patch
minix-3.3.0-girotron-ramroot-progress.patch
minix-3.3.0-girotron-ramroot-read-progress.patch
minix-3.3.0-girotron-ramroot-read-completion.patch
minix-3.3.0-girotron-ramroot-vfs-mount-progress.patch
minix-3.3.0-girotron-init-progress.patch
minix-3.3.0-girotron-init-schedule.patch
minix-3.3.0-girotron-init-ipc.patch
minix-3.3.0-girotron-init-ipc-completion.patch
minix-3.3.0-girotron-init-ipc-trace.patch
minix-3.3.0-girotron-init-ipc-trace-expand.patch
minix-3.3.0-girotron-direct-imgrd-root.patch
minix-3.3.0-girotron-ramroot-fsmod.patch
minix-3.3.0-girotron-direct-imgrd-fsmod.patch
minix-3.3.0-girotron-bios-diskbuf.patch
minix-3.3.0-vm-boot-elf-diagnostic.patch
minix-3.3.0-girotron-ramroot-devnodes.patch
minix-3.3.0-girotron-ramroot-devnodes-convert.patch
minix-3.3.0-girotron-boot-module-read.patch
minix-3.3.0-girotron-bios-readahead-eof.patch
```

O log marca alguns patches como `Already applied with subsequent edits`.
Logo, nem essa listagem prova que os arquivos de patch sem alterações
posteriores reproduzem exatamente os binários. A identificação exata requer
regenerar o manifesto da imagem durante a construção, registrando hashes dos
fontes efetivamente compilados e das fontes entregues nos módulos.

## Teste e comportamento observados

- O usuário confirmou ter testado a imagem e que ela funciona.
- A execução automatizada registrada nesta sessão usou QEMU `pc`/`Opteron_G5`,
  quatro CPUs, VGA `std`, OHCI e teclado/rato USB; foram injetadas oito rodadas
  de eventos e QEMU permaneceu em execução. Porém o runner marcou
  `visible_boot_test=FAIL`, não identificou marcadores de boot/desktop e o
  serial ficou vazio. Portanto esse relatório não é evidência automatizada de
  desktop visível ou de entrega de eventos HID, e não invalida a confirmação
  manual do usuário.
- Manifesto: somente `smp` consta em `features`; não declarar PAE ou AVX como
  habilitados nesta base.

Evidências da execução automatizada:
[`resultado`](./_tools/test-results/girotron-15b-hid-proof-ohci-interrupt-idle-v1.results.txt),
[`serial`](./_tools/test-results/girotron-15b-hid-proof-ohci-interrupt-idle-v1.serial.log),
[`captura PPM`](./_tools/test-results/girotron-15b-hid-proof-ohci-interrupt-idle-v1.ppm),
[`comando QEMU`](./_tools/test-results/girotron-15b-hid-proof-ohci-interrupt-idle-v1.qemu-command.txt).
O relatório de usuário é uma confirmação manual, sem artefato independente
adicional anexado nesta sessão.

## Fidelidade requerida no QEMU

Atualizado em 2026-12-06 11:37 -03:00.

Para validar esta linhagem no alvo HP EliteDesk 705 G1 (BIOS 2014, Radeon R7),
o runner agora usa como perfil padrão quatro CPUs `Opteron_G5`, máquina `q35`
(Q35/ICH9) e adaptador `ati-vga`. São aproximações disponíveis no QEMU, não
reproduções do APU AMD/Kaveri, do FCH AMD, da Radeon R7 ou do BIOS HP; o
firmware usado é SeaBIOS. Não usar Haswell/CPU Intel como evidência para esse
alvo. Um resultado visível só é PASS quando a interface está pronta, nunca
apenas pela linha de handoff VBE. A regra permanente está em
[`AGENTS.md`](./AGENTS.md); a implementação e os parâmetros estão em
[`Run-GiroTron-QEMU-Image.py`](./_tools/Run-GiroTron-QEMU-Image.py).

## Regra obrigatória para futuras derivações

1. Partir somente de
   `girotron-15b-hid-proof-ohci-interrupt-idle-v1.img` e validar o SHA-256
   `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9` antes de qualquer
   build. Os scripts
   [`Build-GiroTron-15b-Final-Image.sh`](./Build-GiroTron-15b-Final-Image.sh),
   [`Build-GiroTron-15b-UsbDrivers-Image.sh`](./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh)
   e o wrapper SYS_AI verificam esse hash.
2. Usar o `BOOT.CFG` dessa mesma imagem; os builders recusam uma fonte de
   configuração que não tenha o mesmo SHA-256 integral da referência.
3. Gravar cada saída em novo arquivo, nunca sobrescrever a base. Produzir o
   manifesto `.modules.json` e comparar todos os módulos e `BOOT.CFG` com esta
   referência.
4. Ao reconstruir, registrar hashes dos patches/fontes realmente aplicados no
   manifesto. Até essa proveniência existir, a lista acima deve ser tratada
   como trilha relacionada com lacuna de atribuição, não como prova binária
   completa.

## Derivacao PAE-only v2 (nao promovida) — 2026-12-06 15:39 -03:00

- Base de entrada: a imagem canonica acima, SHA-256
  `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`.
- Candidata: `_tools/downloads/girotron-15b-hid-proof-pae-only-candidate-v2.img`,
  SHA-256 `2977826b8a6bc6e6a55215cce38d1d4484094dffad35c1a19732368d4fd493bb`.
- O manifesto registra `smp` + `pae`, sem `avx`; BOOT.CFG corresponde a base.
  Modulos alterados: `BOOT`, `KERNEL`, `MOD06_MEMORY`, `MOD09_VM`; os demais
  modulos listados no manifesto permanecem iguais.
- O alias `PAE_VM_ONDEMAND_BOOT_PATCH` identifica o patch que deixa
  `allocmem_prealloc_junk` pre-alocado e altera para demanda apenas
  `allocmem_prealloc_cleared`.
- QEMU visivel: candidato sem tracing pesado FAIL aos 277 s (tela preta e
  saida do QEMU, codigo 0); candidato com tracing FAIL aos 345 s (QMP
  desconectou, sem desktop). A referencia intacta tambem ficou preta e saiu
  com codigo 0 aos 287 s no mesmo perfil. Nenhum resultado e PASS; portanto
  nao promover a candidata nem habilitar AVX.
- Evidencia visual: [candidata 150 s](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-visible-6min-no-trace-screen-150s.png),
  [candidata 270 s](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-visible-6min-no-trace-screen-270s.png),
  [base 120 s](./_tools/test-results/girotron-15b-hid-proof-base-visible-6min-screen-120s.png)
  e [base 240 s](./_tools/test-results/girotron-15b-hid-proof-base-visible-6min-screen-240s.png).
- Diagnostico separado da candidata com VGA padrao: VBE `0x17a`,
  `1280x800x32`, `phys=0xfd000000`, `stride=5120`, RGB `8:16/8:8/8:0`;
  quadro preto aos 50/80 s. Teste invalidado e QEMU encerrado aos 111 s por
  persistencia da tela preta apos o handoff. Rastreio final: CPL3,
  `EIP=0x0805d413`, `CR2=0`, `CR3=0x3fd81000`, `CR4=0x6b0`; sem diagnostico
  `info mem`/`info tlb` pois a conexao QMP adicional expirou.
- Evidencia VGA padrao: [candidata 20 s](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-vga-std-screen-20s.png),
  [50 s](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-vga-std-screen-50s.png),
  [80 s](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v2-vga-std-screen-80s.png)
  e [base 120 s](./_tools/test-results/girotron-15b-hid-proof-base-vga-std-diagnostic-screen-120s.png).

## Retomada da linhagem PAE-only — 2026-12-06 17:20 -03:00

### Identidade da referencia no disco

A referencia canonica continua sendo identificada pelo conteudo, nao por
variantes de nome:

- SHA-256 obrigatorio:
  `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`.
- O arquivo esperado `girotron-15b-hid-proof-ohci-interrupt-idle-v1.img`
  nao foi encontrado no diretorio de downloads durante esta verificacao.
- O arquivo presente
  `girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img` tem
  exatamente o SHA-256 canonico acima. Portanto, e uma copia de conteudo
  identico e pode ser usada como referencia depois de validar o hash; seu nome
  nao a transforma em outra linhagem.
- Nao renomear, sobrescrever ou promover essa referencia por causa desta
  ausencia. O builder aceita o caminho explicitamente por
  `GIROTRON_REFERENCE_IMAGE`; ao retomar, passar o caminho completo desse
  arquivo e manter `GIROTRON_PRESERVE_BOOT_CONFIG=1`. O manifesto da referencia
  esta em `girotron-15b-hid-proof-ohci-interrupt-idle-v1.img.modules.json`.

### Candidata PAE-only v7

- Arquivo: `_tools/downloads/girotron-15b-hid-proof-pae-only-candidate-v7.img`
- SHA-256: `b5e139010bb1a06db5bc6ba859a1b2b6402c8505e8e64d005486f0183d80ebc2`
- Base declarada no manifesto: hash canonico acima.
- Recursos: `smp`, `pae`; AVX nao esta habilitado.
- `BOOT` e identico a referencia: 97.668 bytes,
  `c8eaa522d45dce908e99b457e4bfff5d475c99ee7dac43ef0ed41b912fb273d8`.
- `BOOT.CFG` e identico a referencia: 2.044 bytes,
  `1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd`.
- Modulos alterados: `KERNEL` (223.548 bytes,
  `fbcf73504ccf3846092a398fe1d29427b39adee080d33be881f7d956e7e3752a`),
  `MOD02_RS` (104.711 bytes,
  `2667c6d8a203451c9df619e6971fd3f723f9f7db7ca76e8c3d45ee9d2d098c8a`),
  `MOD06_MEMORY` (108.779.480 bytes,
  `c261f51da8b3bfdf9dc18f33b84f096f773334a6b62c6bae6e31731132cf39d8`) e
  `MOD09_VM` (129.456 bytes,
  `e9d154018a218174cefec7ef69051399657ff1dd21ad430e932588dc9c020386`).
- Modulos inalterados: `BOOT`, `MOD01_DS`, `MOD03_PM`, `MOD04_SCHED`,
  `MOD05_VFS`, `MOD07_TTY`, `MOD08_MFS`, `MOD10_PFS` e `MOD11_INIT`.
- Manifesto integral:
  [`v7.modules.json`](./_tools/downloads/girotron-15b-hid-proof-pae-only-candidate-v7.img.modules.json).

### O que funcionou e o que nao funcionou

1. A tentativa v5 de substituir RS pelo ISO doador nao alterou `MOD02_RS`; o
   hash da imagem permaneceu igual ao da v4 (`7e59216ead0602f2a763585be89e14259edf84b5253356bac89e94edbdb4cded`).
   Essa tentativa nao corrigiu nem testou o problema do RS.
2. Na v6, o binario compilado atual do RS foi inserido, mas o modulo `BOOT`
   tambem foi substituido. A v6 (`d6765b25b76dacc5fd11ebf9ce6d145326191bc9e1ba2943b03821204f87be4e`)
   nao foi usada para validacao e nao e candidata de referencia.
3. Na v7, `MOD02_RS` vem explicitamente de
   `/root/minix-src/obj/destdir.girotron/service/rs`; o manifesto confirma que
   RS mudou e que `BOOT`/`BOOT.CFG` foram preservados. A compilacao terminou
   com codigo 0.
4. Teste visivel v7: QEMU `q35`, VGA `std`, `Opteron_G5`, TCG multithread,
   1 CPU e 1.024 MiB. A tela continuou preta por mais de um minuto depois do
   handoff VBE e a interface GiroTron nao apareceu. O ensaio foi invalidado e
   interrompido aos 171 s, antes do limite maximo de 360 s; nao e PASS.
5. Sondagem QMP repetida: PAE ativo em `CR4=0x6b0`, `CR3=0x094bd000`,
   `EIP=0xf043e740`, `CR2=0xefbfe014`; o buffer de mensagens alcancou
   `PAE VM: st=9 err=0` (`VM READY`). O processador permaneceu em `inb`.
   O diagnostico adicional perdeu a conexao QMP aos 142 s; nao capturou o
   restante das mensagens nem identifica conclusivamente o bloqueio posterior
   a `VM READY`. O antigo panic de divergencia RS foi visto na v4; nao afirmar
   que a v7 ainda tem esse mesmo panic sem nova evidencia.
6. Evidencias: [resultado da execucao principal](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v7-vga-std-1cpu-6min.results.txt),
   [amostras QMP da sondagem](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v7-vga-std-1cpu-diagnostic.qmp-samples.txt)
   e [captura de tela QMP](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v7-live.ppm).

### Mudanca do empacotador para RS

Em 2026-12-06, a implementacao e o wrapper foram ajustados para a substituicao
de `MOD02_RS` usar o binario recem-compilado, e nao um RS antigo presente no
ISO doador:

- [`Build-GiroTron-15b-Final-Image.sh`](./Build-GiroTron-15b-Final-Image.sh):
  linhas 127-128 passam `MOD02_RS` como `--module-file` e registram a mesma
  origem com alias `PAE_RS_BOOT_MODULE`.
- [`replace_girotron_ramroot.py`](./_tools/replace_girotron_ramroot.py):
  linha 436 ativa a substituicao quando `MOD02_RS` esta em `module_files`;
  linhas 477-483 localizam o modulo RS na referencia; linhas 619-623 validam
  o payload; linhas 775-780 gravam o novo modulo na imagem.
- Validacao feita: `python -m py_compile` para o empacotador, `sh -n` para o
  wrapper, build v7 e verificacao do manifesto/hash. Isso nao valida o boot.

### Continuacao segura

Usar somente a imagem de conteudo canonico acima. Definir
`GIROTRON_REFERENCE_IMAGE` para o arquivo `...-smpOK-mouseOK.img` atualmente
presente, reconstruir em um novo nome e exigir que o manifesto confirme
`base_image.sha256`, `BOOT` e `BOOT.CFG` iguais a referencia. Nao habilitar AVX
nem promover a v7. Investigar o estado posterior a `PAE VM: st=9` com uma
captura QMP final confiavel; so testar quatro CPUs depois do boot PAE de uma
CPU avancar, e so comecar AVX quando PAE alcancar a interface em teste visivel.

### Candidata PAE-only v12-v14 — estado em 2026-12-06 21:47 -03:00

Base mantida sem alteracao:

- Arquivo: `girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img`
- SHA-256: `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`
- `BOOT.CFG` canonico: SHA-256
  `1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd`.

| Candidata | SHA-256 | Resultado |
|---|---|---|
| `girotron-15b-hid-proof-pae-only-candidate-v12-ati-vbe-bar-fallback.img` | `1a3e03fa04eaa864a80515fe650a14f43a442d5c6df1c6ee4475936966015b6c` | QEMU visivel ATI/OHCI, 1 GiB: PAE observado (`CR4=0x6b0`), mas sem interface; FAIL. |
| `girotron-15b-hid-proof-pae-only-candidate-v13-fb-pci-acl.img` | `1a3e03fa04eaa864a80515fe650a14f43a442d5c6df1c6ee4475936966015b6c` | Identica a v12; ACL alterada na fonte nao foi incluida no `DESTDIR`. Nao repetir como novo teste. |
| `girotron-15b-hid-proof-pae-only-candidate-v14-fb-pci-acl-staged.img` | `44b46194b6d698c305ae4bdeecf1ce1600d4aee703dd780e5fbb4eebff74f4c0` | Build PASS, mas teste QEMU visivel ainda pendente; nao promover. |

O `MOD06_MEMORY` de v13 (`1d1c7ee2824edec2852f5c5a9048b3f18b445efd07d8515f2ab3b914d2004525`)
mudou na v14 para
`7d4c4fecc7ef633c3aca0686ae046d232ff11140689f0e00a77b0955f2fe1600`.
O manifesto v14 registra recursos `smp` + `pae`, lista
`KERNEL`, `MOD02_RS`, `MOD03_PM`, `MOD05_VFS`, `MOD06_MEMORY`, `MOD07_TTY` e
`MOD09_VM` como alterados em relacao a base, e confirma `BOOT.CFG` identico a
base e a fonte. AVX nao esta habilitado.

#### Correcao de empacotamento da ACL

- [`Build-GiroTron-RAMRoot-Image.sh`](./Build-GiroTron-RAMRoot-Image.sh),
  linhas 118-134: quando `GIROTRON_PAE=1`, verifica ou aplica a ACL ao
  `DESTDIR/etc/system.conf` antes de criar o root filesystem. Foi esta
  sincronizacao que faltou na v13.
- [`minix-3.3.0-pae-fb-pci-acl.patch`](./minix/patches/minix-3.3.0-pae-fb-pci-acl.patch),
  linhas 1-12: concede IPC `pci` ao `fb` e limita acesso PCI as classes VGA
  `3/0` e `0/1`. A politica aplicada esta em
  `/root/minix-src/obj/destdir.girotron/etc/system.conf`, linhas 581-586.
- Manifesto: [`v14.modules.json`](./_tools/downloads/girotron-15b-hid-proof-pae-only-candidate-v14-fb-pci-acl-staged.img.modules.json).
- Resultado v12: [`v12.results.txt`](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v12-ati-ohci-visible-1gb.results.txt);
  amostras QMP: [`v12.qmp-samples.txt`](./_tools/test-results/girotron-15b-hid-proof-pae-only-candidate-v12-ati-ohci-visible-1gb.qmp-samples.txt).

Validacoes v14: build terminou com codigo 0; `sh -n` passou; `patch --dry-run`
passou contra o `DESTDIR`; manifesto/hash confirma imagem-pai canonica,
`BOOT.CFG` preservado, PAE presente e AVX ausente. Nao foi iniciado um teste
QEMU visivel para esta candidata nesta sessao; portanto, **nao ha resultado
visual v14**. O proximo passo continua sendo executar a v14 no QEMU visivel,
com SeaBIOS, Q35/ICH9, `Opteron_G5`, ATI, OHCI, quatro CPUs, 1.024 MiB e limite
de 360 s. Se a interface nao aparecer em ate um minuto apos o handoff VBE,
invalidar o ensaio e investigar antes de promover ou iniciar AVX.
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