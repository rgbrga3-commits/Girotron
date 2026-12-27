#!/usr/bin/env python3
"""Acrescenta as secoes 8.21 (S22) e 8.22 (relatorio do PC real) ao inventario.

Uso: python3 _tools/tmp-doc-append-s24.py
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"

TEXT1 = """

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
* `_tools/tmp-verify-loop.sh` -> binario da imagem = destdir;
  `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK` (0 FALHOU).
"""


def main():
    with DOC.open("a", encoding="utf-8", newline="\n") as handle:
        handle.write(TEXT1)
    print("acrescentado a", DOC)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())