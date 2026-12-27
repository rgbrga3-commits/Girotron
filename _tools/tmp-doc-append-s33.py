#!/usr/bin/env python3
"""Acrescenta a seccao 8.25 (sonda a pedido, registo de video no LBA 1, auto do
boot)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"

TEXT1 = """

## 8.25 Relatorio 3 do PC real: lentidao do HD (sonda a pedido), registo persistente do modo de video e o auto (opcao 1) do boot (2026-12-20e)

Relato do operador:
1. "ainda existe muita lentidao quando a interface toca em algo relacionado ao
   HD (processos lentos desnecessarios) -- retire sondas de verificacoes de
   espaco e coloque ... quando o utilizador clicar sobre alguma unidade, mas
   so' quando o utilizador necessitar, e nao em todos os processos que envolvem
   o HD";
2. "o painel (janela) que altera a resolucao e cor do monitor nao consegue
   gravar -- o processo de dados deve se manter ... em registos persistentes
   imunes ao reinicio da maquina e nao em unidade USB pois nao existe processo
   capaz de gravar no disco USB";
3. "corrija o auto (opcao 1) do boot para selecionar e entrar no HCI correto
   pois nao esta conseguindo selecionar a entrada e nao abre a interface do
   GiroTron".

### (1) Sonda de volumes a pedido (clique esquerdo / F5)

A sonda do desktop (`eolite_diag_child`) abria e montava TODAS as particoes do
HD no arranque e em cada ronda: `open()` + `gfat_mount`/`gntfs_mount` +
`gfat_volume_info`/`gntfs_volume_info` (espaco livre). Na sonda do operador
(18:58:30 e 18:58:58) isso sao duas rondas completas:

    diag: sonda /dev/c0d0p0 16 ms (monta=1 open=0)
    diag: sonda /dev/c0d0p1 16 ms
    diag: sonda /dev/c0d0p2 50 ms
    diag: sonda /dev/c0d0p3 250 ms
    diag: total 350 ms   (e outra vez 300 ms 28 s depois)

Agora:
* `eolite_diag_full` (F5) e `eolite_diag_target` (a unidade em que se clicou)
  controlam o que e' sondado. Sem nenhum dos dois o filho faz APENAS o
  recenseamento de nomes (`/dev` + tabela de particoes, 16 ms) e anuncia as
  unidades em `src|` -- o Goto mostra-as sem abrir nada;
* **botao esquerdo numa unidade** (lista "Unidades" do Eolita) chama
  `eolite_diag_request(device)`: so' essa particao e' aberta, montada e medida
  (tamanho/espaco livre), num filho;
* o F5 continua a pedir a sonda completa (`eolite_diag_full = 1`);
* o resumo passa a dizer `N a pedido (clique/F5)`.
"""

TEXT2 = """
### (2) Registo persistente do modo de video (LBA 1 do disco fixo)

O painel IMPLANTAR escrevia no `BOOT.CFG` do ISO9660 -- que vive no pendrive,
e o MINIX nao tem escrita USB: no PC real a gravacao falhava sempre. O registo
passa a viver num **sector do disco fixo (AHCI)**:

* `video_record_write()` (desktop) grava no **LBA 1** de `/dev/c0d0` (ou c0d1,
  c1d0...) o sector: `"GTVESA01"` + largura + altura + bpp + soma dos 20
  primeiros bytes (tudo little-endian). So' grava se o MBR tiver assinatura
  55AA e a 1a particao comecar em **LBA >= 2** (tipico 2048): o LBA 1 e' o
  espaco entre o MBR e a 1a particao. O sector original fica em backup e o
  "cancelar ajustes" repoe-o (`video_record_restore`);
* o monitor de arranque (`sys/arch/i386/stand/boot/boot2.c`) le o LBA 1 dos
  discos BIOS 0x80..0x83 (`girotron_vesa_record()`, com `set_geometry()` e
  `readsects()` da biosdisk_ll) e, se o registo for valido, chama
  `vbe_override_set("WxHxBB")` (`sys/arch/i386/stand/lib/vbe.c`);
* `command_vesa()` passa a ignorar o `vesa ...` do `BOOT.CFG` quando ha
  registo: o modo escolhido pelo utilizador manda; se o firmware nao tiver
  esse modo, o registo e' ignorado e fica o do `BOOT.CFG`;
* `_tools/tmp-build-monitor.sh` passa a copiar tambem `vbe.c` e `vbe.h`.

Formato do registo (512 B): 0..7 `GTVESA01`; 8..11 largura; 12..15 altura;
16..19 bpp; 20..23 soma dos bytes 0..19.
"""

TEXT3 = """
### (3) O auto (opcao 1) do boot: `vesa on` -> `vesa 1024x768x32`

Ensaio S32 (disco de teste com o registo `800x600x32` no LBA 1): o monitor
aplicou o modo (o ecra passou a 800x600) mas o desktop ficou preso:

    GiroTron Desktop: aguardando framebuffer: tentativa 1/40, errno 22:
    Invalid argument

-- o framebuffer do GiroTron nao abre em 800x600; o mesmo acontece ao
`vesa on` da opcao 1 quando o EDID/safe mode cai noutro modo (era a causa do
"nao abre a interface do GiroTron" na opcao 1). As opcoes 2..5 sempre usaram
`vesa 1024x768x32` e abrem.

`_tools/tmp-menu7-patch.py` passa a gerar a opcao 1 com `vesa 1024x768x32`
(mesmo tamanho da linha: `vesa on         ` -> `vesa 1024x768x32`), mantendo
`girotron_usb_controller=ehci+ohci` (o HCI "auto"). O registo persistente
continua a mandar sobre esta linha.

### Testes

* **149 OK** nas 6 suites; novos contratos: sonda so' no clique/F5
  (`eolite_diag_full`/`eolite_diag_target`, `eolite_diag_request`), registo no
  LBA 1 (formato, MBR/start>=2, backup/restore), monitor
  (`girotron_vesa_record`, `readsects(&ll, 1, 1, ...)`, `vbe_override_set`,
  override no `command_vesa`).
* `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.

### Ensaios no QEMU

* S32 (`test-results/s32-0.png`..`s32-2.png`): disco 0 = imagem, disco 1 =
  disco sintetico com o registo `800x600x32` no LBA 1. O monitor leu o registo
  (ecra a 800x600 desde o arranque) e o desktop ficou em `aguardando
  framebuffer ... errno 22` -- prova de que a leitura do registo funciona e de
  que modos diferentes de 1024x768x32 nao abrem a interface.
* S33 (`test-results/s33-1.png`): mesmo ensaio com `1024x768x32` -- a
  interface abre normalmente (mecanismo validado ponta a ponta).

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `640b6cf6a86ff95f232971f7e48dc0a4f32908d660dc6890c68d687dd74dbd20`;
* `BOOT` 98 796 B (registo de video); `rc.local` 108945 B / `59a01fed...`;
  `service/usbd` `6af521c5...`.
"""


def main():
    text = DOC.read_text(encoding="utf-8")
    if "## 8.25" in text:
        print("ja' existe")
        return 0
    DOC.write_text(text.rstrip("\n") + "\n" + TEXT1 + TEXT2 + TEXT3,
                   encoding="utf-8", newline="\n")
    print("8.25 acrescentado")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
