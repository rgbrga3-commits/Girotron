#!/usr/bin/env python3
"""Acrescenta a seccao 8.26 (fb_query: direccao do ioctl; 800x600 e 1280x1024
abrem a interface)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"

TEXT = """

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
"""


def main():
    text = DOC.read_text(encoding="utf-8")
    if "## 8.26" in text:
        print("ja' existe")
        return 0
    DOC.write_text(text.rstrip("\n") + "\n" + TEXT, encoding="utf-8",
                   newline="\n")
    print("8.26 acrescentado")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())