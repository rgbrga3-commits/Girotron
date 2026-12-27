# Montagem das imagens GiroTron

Uma imagem GiroTron é uma **ISO híbrida** (arranca de CD ou de pendrive) com
o `BOOT`/`KERNEL` do MINIX, os **módulos** dos servidores e uma **RAM-root de
320 MiB** (`mod06_memory`) que leva o `/usr`, `/etc` e o desktop.

## Anatomia da imagem S61 (entregável)

```
_tools/downloads/girotron-15b-llama2-final-menu7-model.img
396 361 728 bytes   sha256 0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119
```

| Parte | Conteúdo |
|---|---|
| `BOOT` | 97 916 B — monitor com `nextboot` (opção 7), menu 1..7, senha do LBA 2 |
| `KERNEL` | 215 320 B — SMP, não-PAE, AVX/XSAVE, `SYS_AI` |
| `BOOT.CFG` | 1 785 B (cabe num bloco ISO de 2048 B) |
| `mod01_ds` | DS (servidor de nomes) |
| `mod02_rs` | RS (servidor de recursos) |
| `mod03_pm` | PM (gestor de processos) |
| `mod04_sched` | SCHED |
| `mod05_vfs` | VFS (190 895 B) |
| `mod06_memory` | RAM-root comprimida (~85 MB; 320 MiB descomprimida) |
| `mod07_tty` | TTY |
| `mod08_mfs` | MFS |
| `mod09_vm` | VM (125 200 B, não-PAE) |
| `mod10_pfs` | PFS |
| `mod11_init` | INIT |
| MBR entrada 3 | FAT32 de 96 MiB (tipo `0x0C`) com `TinyChat15M.bin` + `tokenizer.bin` |

### `BOOT.CFG` (conteúdo real da S61)

```
banner=Welcome to GiroTron
banner=GIROTRON BUILD ID: 20261202-5cab9c81
banner=Carregando GiroTron. Tela pode ficar preta ate o desktop.
banner=Tempo de carga estimado: ate 5 minutos.
clear=1
timeout=10
default=1
menu=GiroTron (VBE; HDC USB auto 0xDA):vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=console girotron_hdc=yes girotron_hdc_raw_device=auto-usb0 girotron_usb_experimental=yes girotron_usb_controller=ehci+ohci
menu=USB forcado UHCI (HDC USB auto 0xDA):... girotron_usb_controller=uhci+ohci
menu=USB forcado OHCI (HDC USB auto 0xDA):... girotron_usb_controller=ohci
menu=USB forcado EHCI (HDC USB auto 0xDA):... girotron_usb_controller=ehci+ohci
menu=USB forcado xHCI (HDC USB auto 0xDA):... girotron_usb_controller=xhci+ohci
menu=Shell MINIX (login; sem HDC/USB):multiboot /kernel rootdevname=imgrd console=console girotron_console_login=yes
menu=Pular boot (INT 0x18 -> proximo dispositivo):nextboot
load=/mod01_ds
load=/mod02_rs
...
load=/mod11_init
!
```

Regras do `BOOT.CFG` (ver `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.1):

* O número do menu vem da **posição da linha** `menu=` (o texto não leva
  número; `N - ...` apareceria como `1. 1 - ...`).
* `default=N` é 1-based.
* O ficheiro **tem de caber em 2048 B**; se crescer, o registo ISO9660 tem de
  ser reescrito no próprio sítio (não mover o extent).

## Cadeia de montagem

```
MINIX 3.3.0 (limpo)  +  minix/patches/*.patch  ──►  /root/minix-src (com patches)
                                                         │
                       nbmake-i386 + tooldir ────────────┤
                                                         ▼
                    KERNEL, BOOT, mod01..mod11  ──►  Build-GiroTron-15b-Final-Image.sh
                                                         │
   Build-GiroTron-RAMRoot-Image.sh  (destdir -> RAM-root 320 MiB) ─┐
                                                         ▼         ▼
                                        girotron-15b-*.img (linha 15b)
                                                         │
   Make-Llama2Image.sh        (girotron_llm, player, tokenizer na RAM-root)
   tmp-menu7-patch.py         (menu 1..7 no BOOT.CFG)
   Make-GiroTron-Llama2ModelFat.sh + Add-GiroTron-Llama2ModelPartition.py
                                                         ▼
                            girotron-15b-llama2-final-menu7-model.img
                                                         │
   Patch-GiroTron-RamRootFile.py  (correcções por sessão: etc/girotron-netinit, ...)
                                                         ▼
                                                   imagem entregável
```

### Utilitários de imagem (`_tools/`)

| Script | O que faz |
|---|---|
| `Extract-GiroTron-RamRoot.py` | Extrai o `mod06_memory` e descomprime a RAM-root (`*.mfs`). |
| `Patch-GiroTron-RamRootFile.py` | Substitui **um** ficheiro da RAM-root dentro da imagem. |
| `replace_girotron_ramroot.py` | Substitui a RAM-root inteira. |
| `Dump-GiroTron-BootConfig.py` | Mostra o `BOOT.CFG` da imagem. |
| `Patch-Girotron-Menu.py` / `tmp-menu7-patch.py` | Reescreve o menu do `BOOT.CFG`. |
| `tmp-modsha.py`, `tmp-modsize.py`, `tmp-mfdump.py`, `tmp-lsdir-ramroot.py` | Compara/hash/tamanho de módulos e lista a RAM-root. |
| `tmp-s61-img.py`, `tmp-s61-netdiag.py`, `tmp-s61-inspec.py`, `tmp-s61-kernel.py` | Ferramentas da sessão S61 (imagem de ensaio, inspecção, kernel). |
| `ppm_to_png.py`, `Crop-GiroTron-Ppm.py` | Capturas do framebuffer. |
| `Build-GiroTron-*.sh`, `Make-*.sh` | Builders por linha/experiência. |
| `tests/` | Suite unittest (318 testes). |

## Regras de montagem (não repetir erros)

1. **Base única**: os builders verificam o SHA-256 da base e recusam outra.
   A linha actual é a **15b sem-PAE**; nunca misturar com a PAE/v69.
2. **`usr/etc/rc.local`** da RAM-root tem de ser o da
   `girotron-15b-eolita-noscan.img`: **109 963 B**, sha `10bf8f89…`. Outro `rc`
   (p. ex. `girotron_x86.rc`, 106 106 B) faz **desaparecer as unidades do HD
   real**.
3. **Nada de `mount` novos nem `/service/devman` antes do `mount`** no `rc`.
4. **`hdaudio` nunca no arranque** (só depois de as partições estarem montadas).
5. **Rede só a pedido** (`girotron-netinit`).
6. **Sem logotipo do kernel** (`announce()`).
7. Depois de qualquer alteração: extrair e comparar hashes (`tmp-modsha.py`) e
   correr a suite.

## Hashes das entregas recentes

| Sessão | sha256 da imagem | Notas |
|---|---|---|
| S61 | `0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119` | `etc/girotron-netinit` 64 439 B `aee6fd4b…` (rede: `-config`, verificação dupla, `diagnostico_vfs`) |
| S60 | `09e123073f1543745f6d25aae5e3d05d7114d5dff476082538f8afeb97bf7192` | guardião do lock, 4 tentativas de `service up` (`.img.s60-bak`) |
| S59 | ver `_tools/S44-DIAGNOSTICO-REDE.md` sec. 25 | driver `bcm5762` novo |
| base llama2/menu7 | `f71edafd…` (§6 do inventário) / `df55d8f7…` (ref) | menu 1..7 + FAT32 do modelo |

O histórico completo (S44–S61) está em
[`../_tools/S44-DIAGNOSTICO-REDE.md`](../_tools/S44-DIAGNOSTICO-REDE.md) e em
[`../CONTINUAR-PROJETO.md`](../CONTINUAR-PROJETO.md).

