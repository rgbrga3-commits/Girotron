# Componentes do MINIX do GiroTron

Mapa dos ficheiros que o projecto acrescenta ou altera sobre o **MINIX 3.3.0**.
Tudo o que não está aqui é MINIX original (ou está num dos 203 patches de
`minix/patches/`).

## 1. Comandos (`minix/commands/`)

| Caminho | Tamanho | Papel |
|---|---|---|
| `girotron/girotron_desktop.c` | 873 kB | **O desktop**: janelas, dock A–Z, barra, modais, Eolita, console, Shell, player, IA, status, processos, associações, senha, rede, som. |
| `girotron/girotron.c` | 35 kB | Consola GiroTron (host e MINIX) + `--desktop`. |
| `girotron/girotron_fat.c/.h` | 91 kB | FAT12/16/32 em espaço de utilizador: ler, escrever, truncar, criar, remover, formatar. |
| `girotron/girotron_ntfs.c/.h` | 150 kB | NTFS só-leitura (regras do KolibriOS). |
| `girotron/girotron_pkg.c/.h` | 17 kB | `pkgin`: índice, `install`, `remove`, `installed`. |
| `girotron/girotron_http.c/.h` | 20 kB | Cliente HTTP (sem TLS) do `pkgin`. |
| `girotron/girotron_inflate.c/.h` | 15 kB | INFLATE/gzip próprio (sem zlib). |
| `girotron/girotron_tar.c/.h` | 11 kB | Leitura de tar (inclui base-256 GNU). |
| `girotron/girotron_ipc_client.c` | 10 kB | Cliente IPC do serviço HDC. |
| `girotron/girotron_assoc.c/.h` | 3 kB | Associações de ficheiros (extensão → programa). |
| `girotron_pkgin/girotron_pkgin_main.c` | 0,7 kB | `main()` do `/usr/bin/pkgin`. |
| `girotron_llm/` | — | Serviço/cliente llama2: `run.c`, `girotron_llm_main.c`, `girotron_attention.h`, `girotron_llm_sampler.h`, `girotron_llm_hdc_context.h`, `girotron_llm_client.c`, `girotron_llm.h`, `PLANO-LLM.md`. |
| `girotron_sonda/sonda.c` | 21 kB | A sonda (só leitura de `/var/run`). |
| `player/player.c` | 25 kB | Leitor de áudio WAV (`/dev/audio`, `/dev/mixer`). |
| `girotron_player/player.c` | 5 kB | Variante pequena do player usada pelo desktop. |
| `devmand/main.c` | 30 kB | `devmand`: arranque assíncrono de drivers (PCI/USB), correspondência por especificidade. |
| `girotron_bootlog.c` | 15 kB | Registo de arranque estruturado. |
| `girotron_rawprobe.c` | 10 kB | Sonda crua do disco (MBR/regiões). |

## 2. Drivers (`minix/drivers/`)

| Caminho | Papel |
|---|---|
| `audio/hdaudio/hdaudio.c` | Driver Intel HDA/Azalia: controlador, codec, mixer, `/dev/audio`. |
| `storage/ahci/ahci.c` | Driver AHCI (101 kB): portas, comandos, partições do HD do HP. |
| `usb/usbd/` | `usbd` (núcleo) + `ohci`, `uhci`, `ehci`, `xhci`, `hcd_schedule.c`, `hcd_ddekit.c`, `usbd_i386.c`. |
| `usb/usb_hid/usb_hid.c` | Teclado/rato USB HID (interrupção). |
| `video/fb/fb.c` | Framebuffer VBE (`/dev/fb0`). |

## 3. Servidores (`minix/servers/`)

| Caminho | Papel |
|---|---|
| `girotron/main.c` | `/service/girotron`: memória vectorial HDC, journal, IPC por blocos. |
| `girotron/store.c` | Armazenamento/journal do serviço HDC. |
| `girotron/raw_device.c`, `girotron_hdc_raw.c`, `girotron_hdc_region.c` | Acesso cru ao disco por regiões. |
| `minixai/main.c` | `/service/ai_netd`: cluster Master/Slave TCP (porta 8080), treino distribuído. |
| `minixai_kernel_test/main.c` | Prova da chamada ao sistema `SYS_AI`. |

## 4. Bibliotecas (`minix/lib/`)

| Caminho | Papel |
|---|---|
| `libminixai/kernels.inc` | Corpo dos kernels, incluído **duas vezes** (escalar e AVX). |
| `libminixai/kernels_scalar.c` / `kernels_avx.c` | Instâncias ANSI C e `-mavx -mfma`. |
| `libminixai/dispatch.c` | Escolha por `CPUID`/`XGETBV`. |
| `libminixai/model.c`, `mamba.h` | Motor Mamba/SSM: passo, retropropagação, SGD, serialização. |
| `libminixai/kernel_test.c` | Teste do kernel no próprio MINIX. |
| `libddekit/src/usb_client.c`, `usb_server.c`, `msg_queue.c`, `dde.c`, `semaphore.c` | USB por DDEKit. |

## 5. Cabeçalhos (`minix/include/minix/`)

`girotron_hdc.h`, `girotron_hdc_raw.h`, `girotron_hdc_region.h`,
`girotron_ipc.h`, `minixai.h` (ABI do `SYS_AI`, cabeçalho de fio, ids de
tensor, descritor de arena).

## 6. `releasetools` (`minix/releasetools/`)

| Ficheiro | Papel |
|---|---|
| `girotron-netinit.sh` | Activação da rede a pedido (64 439 B, S61). |
| `girotron-15b-rc.local` | `rc.local` da linha 15b (112 170 B; o da imagem é o da eolita-noscan, 109 963 B). |
| `girotron_x86.rc` | `rc` do build GiroTron (106 106 B) — **não** usar nas imagens do HP. |
| `girotron_rawprobe_rc.sh` | `rc` do ensaio de sonda crua. |
| `girotron-devmadm-block.sh`, `girotron-devmand-run.sh` | Scripts do `devmand` para o bloco/USB. |
| `girotron_usb_mbr.S` | MBR do pendrive de ensaio. |
| `girotron-netinit.sh.s45-bak`, `.s49-bak`, `.s50-bak2`, `.s45-new` | Histórico do script. |

## 7. Patches (`minix/patches/` — 203)

Aplicados por `apply-girotron-minix-patches.sh` (respeita `GIROTRON_PAE=0|1` e
`GIROTRON_AVX=0|1`). Por família:

| Família | Exemplos | O que resolve |
|---|---|---|
| **ramroot / imgrd** | `girotron-ramroot`, `girotron-ramroot-compress`, `girotron-ramroot-devnodes`, `girotron-direct-imgrd-root`, `imgrd-iovec-*` | Arranque directo da RAM-root comprimida, nós de dispositivo, validação de iovec. |
| **boot / monitor** | `girotron-boot-default`, `girotron-boot-module-read`, `girotron-vbe-deferred`, `girotron-vbe-handoff`, `girotron-hide-fb-bootlogo`, `girotron-bios-diskbuf` | Ordem do boot, VBE depois dos módulos, leitura dos módulos pelo BIOS. |
| **init** | `girotron-init-ipc*`, `girotron-init-progress`, `girotron-init-schedule`, `girotron-init-runcom-*` | Arranque do `init`, IPC e progresso no serial. |
| **vfs / mfs / pm** | `vfs-worker-lost-wakeup`, `vfs-block-write-trace`, `mfs-block-safecopy-trace`, `pm-exit-trace` | Perda de wakeup do worker do VFS, traces de bloco/safecopy, saída de processos. |
| **pci / devmand** | `pci-acl-error-propagation`, `devmand-async-driver-start`, `devmand-match-specificity`, `devmand-dispatch-trace` | Propagação de erros de ACL, arranque assíncrono e correspondência de drivers. |
| **pckbd / input** | `pckbd-aux-resend`, `pckbd-mouse-enable`, `input-init-trace` | Teclado/rato PS/2 (o `pckbd` do HP). |
| **usbd / xhci / usb** | `usbd-i386`, `usbd-event-guard`, `usb-hid-dispatch-fix`, `xhci-legacy-handoff`, `usb-storage-*`, `usb-forced-legacy-optin` | Pilha USB completa, xHCI, armazenamento em massa, válvula `girotron_usb_legacy`. |
| **PAE / VM** | `pae-i386`, `pae-vm-ondemand-boot`, `pae-framebuffer-map`, `pae-vm-scattered-phys`, `pae-pagefault-context-diag`, `pae-exception-signal-delivery-fix` | Linha PAE (v69) e diagnósticos de page fault. |
| **SMP** | `smp-init-sipi-protocol`, `smp-ap-startup-tsc-timeout`, `smp-percpu-entry-msr`, `smp-target-init-deassert`, `smp-max-cpus` | Acordar as APs e arrancar o SMP. |
| **AVX / XSAVE** | `xsave-avx`, `sys-ai-fpu-migration`, `sys-ai-self-migration*` | `XSAVE`/`AVX` e migração de estado FPU nos serviços de IA. |
| **SYS_AI** | `sys-ai`, `sys-ai-service`, `sys-ai-vm-config`, `sys-ai-windows`, `sys-ai-single-wakeup` | Chamada ao sistema do motor de IA, arenas e janelas de memória. |
| **diagnóstico** | `*-trace`, `*-debugcon`, `girotron-init-ipc-trace*`, `pae-probe-*` | Rastos no serial/debugcon usados nas sondas. |

## 8. Cópias de apoio

* `minix/upstream-stand/` — monitor de arranque do MINIX (boot, bootxx, cdboot,
  mbr, libsa) para consulta.
* `sys/`, `src/`, `tests/` — cópias de `boot2.c`, `bootmenu.c`, `vbe.c` e
  testes C usados nas análises.

