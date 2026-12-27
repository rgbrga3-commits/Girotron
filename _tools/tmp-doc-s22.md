
## 8.21 Configuracao do monitor (VBE) — janela no clique da resolucao, IMPLANTAR grava o BOOT.CFG e reinicia (2026-12-20)

Pedido do operador (opcao escolhida: mudanca APOS reiniciar): ao clicar na
resolucao ("VBE WxH") da barra de topo abre a janela **CONFIGURAR MONITOR
(VBE)** com dois seletores -- resolucao (as maiores que 1024x768 em cima, as
menores em baixo: 1600x1200, 1280x1024, 1024x768, 800x600, 640x480) e cores
(16/32 bits) -- e o botao **IMPLANTAR**. IMPLANTAR grava a escolha na linha
`vesa WxHxBB` da entrada 1 do BOOT.CFG e abre o **modal de reinicio** (o mesmo
do CTRL+ALT+DEL, com temporizador de 10 s). Se o utilizador sair do modal
temporizado (ESC ou clique fora da caixa), os ajustes do monitor sao
cancelados (o BOOT.CFG original e' reposto).

### Porque nao ha mudanca em tempo real

* O `/service/fb` da imagem (77 586 B, sha `6b67aefb…`, strings `GiroTron VBE`)
  e' o driver do projeto (`minix/drivers/video/fb/arch/i386/fb_arch.c`): o
  `arch_put_varscreeninfo()` devolve `EINVAL` sempre que `xres/yres/bpp`
  diferem do modo fixado no arranque, e o `arch_fb_init()` le o modo uma unica
  vez do `GET_KINFO_FRAMEBUFFER` do kernel.
* O modo VBE e' fixado pelo boot loader por BIOS (`sys/arch/i386/stand/lib/vbe.c`,
  `vesa on` / `vesa 1024x768x32`); em execucao o MINIX nao tem chamada a BIOS
  (vm86) nem driver Radeon. O `KERNEL`/`MOD09_VM` mantem-se os da base.
* O kernel e o fb aceitam 16 bpp (RGB565) e 32 bpp (`framebuffer_info_valid` /
  `framebuffer_clock_field_valid` em `pre_init.c`; validacao 16/32 no
  `open_framebuffer()`).
* Recuperacao: as entradas 2..5 do menu continuam com `vesa 1024x768x32`; se o
  firmware nao tiver o modo escolhido na entrada 1, escolhe-se outra no menu.

### Implementacao (so' `minix/commands/girotron/girotron_desktop.c`)

1. **Botao no topo.** O texto `VBE WxH` passou a ter fundo redondo (como o
   `SOM`) e caixa de clique (`video_mode_box()`); o clique abre a janela
   (`video_modal_open()`), que tambem abre no estado dos seletores a partir do
   modo actual (`screen_width/height`, `framebuffer_bits_per_pixel`).
2. **Janela modal** (`draw_video_modal()`, `video_modal_click()`,
   `video_modal_key()`): lista das 5 resolucoes (actual marcada a verde
   `(actual)`), botoes `16 BITS`/`32 BITS`, `IMPLANTAR`, mensagem de estado;
   teclado: setas mudam a resolucao, esquerda/direita as cores, TAB muda o
   foco, ENTER implanta, ESC fecha; clique fora fecha.
3. **IMPLANTAR** (`video_apply_pending_mode()`): se a escolha for o modo
   actual nao faz nada; senao `video_bootcfg_apply_mode()`:
   - abre `/dev/c0d0p0` (ISO9660 da imagem), le o PVD no sector 16, o
     directorio raiz (record em `pvd+156`, extensao em `+2`, tamanho em `+10`)
     e o record `BOOT.CFG;1`;
   - le o BOOT.CFG (extensao 71, 1785 B), guarda o original em RAM (backup);
   - troca o comando `vesa ...` da PRIMEIRA linha `menu=` (a entrada 1, do
     `default=1`) por `vesa WxHxBB`;
   - grava o bloco de 2048 B e acerta o tamanho do ficheiro no directory record
     (`+10` little-endian, `+14` big-endian);
   - abre o modal de reinicio: `restart_open_modal("configuracao do monitor")`.
4. **Cancelar.** `restart_modal_cancel()` (ESC no modal ou clique fora da
   caixa -- o modal passou a tratar o rato: `restart_modal_confirm()` nos
   botoes REINICIAR/APAGAR) chama `video_cancel_pending_adjustments()`, que
   repoe o BOOT.CFG original (`video_bootcfg_restore()`).
5. **`open_framebuffer()` corrigido para arrancar noutro modo.** O servico fb
   da imagem nao tem `FBIOGET_VSCREENINFO`; o codigo pedia
   `FBIOPUT_VSCREENINFO(1024x768x32)` e usava a propria struct (o PUT so
   valida e o servico recusa outro modo com `EINVAL`): um arranque em
   `vesa 800x600x16` falhava no desktop. Agora le o modo real por
   `sys_getinfo(GET_KINFO_FRAMEBUFFER)` (novos includes `<minix/syslib.h>` e
   `<machine/framebuffer.h>`): xres/yres/bpp, mascaras RGB e `stride` do
   kernel; o PUT 1024x768x32 fica so' como reserva se o kernel nao responder.

### Testes

* `_tools/tests/test_girotron_eolita_ui.py`: classe nova
  `MonitorConfig20261220` (6 contratos: lista de resolucoes acima/abaixo de
  1024x768, janela com 2 seletores + IMPLANTAR, clique no topo abre a janela,
  escritor ISO/BOOT.CFG + reposicao, IMPLANTAR abre o modal de reinicio e o
  cancelar repoe, leitura do modo real por `GET_KINFO_FRAMEBUFFER`) ->
  **39 OK**; `test_girotron_sonda` 75 OK; `test_girotron_uiG_regressions` 4 OK.
