#!/usr/bin/env python3
"""Acrescenta a "Ronda s" (2026-12-20b) ao CONTINUAR-PROJETO.md (CRLF).

Uso: python3 _tools/tmp-doc-continuar-ronda-s.py
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "CONTINUAR-PROJETO.md"

LINES = [
    "",
    "## Ronda s (2026-12-20b): relatorio do PC real -- 1366x768, BOOT.CFG,",
    "FUNDO no Eolita, Associacoes com foco/X e icone de som",
    "",
    "Ver `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.21 e §8.22 (implementacao,",
    "ensaios e hashes). Resumo do que mudou em",
    "`minix/commands/girotron/girotron_desktop.c`:",
    "",
    "- `video_mode_rows[]` passa a incluir `1366x768` (acima de 1024x768); o",
    "  layout do modal saiu dos numeros a mao para macros `VIDEO_ROWS_Y`,",
    "  `VIDEO_CORES_Y`, `VIDEO_BPP_Y`, `VIDEO_IMPLANT_Y` e `VIDEO_MESSAGE_Y`.",
    "- BOOT.CFG: `video_bootcfg_devices[]` + `video_bootcfg_open()` procuram o",
    "  ISO9660 em `c0d0p0`..`c0d3p0`, `usb_disk0`..`usb_disk3` e `p1`..`p3` (no HP",
    "  o `/dev/c0d0p0` e' o disco interno, nao o ISO -- era o \"ERRO 2\").",
    "- Eolita: botao `FUNDO` (`EOLITE_TBTN_WALLPAPER`) fixa a imagem aberta como",
    "  fundo do ambiente de trabalho, esticada a todo o ecra",
    "  (`wallpaper_set_from_eolite()` / `wallpaper_draw()`).",
    "- Associacoes: bordas com cor de foco, \"X\" a' direita de cada linha",
    "  (`assoc_click()`/`assoc_delete_row()`, ligados em `click_window`) e DELETE",
    "  no teclado quando o foco esta' na lista.",
    "- Icone de som: `som_icon_box()` encosta o SOM a' esquerda do icone de",
    "  reiniciar/desligar e `handle_click()` testa esse icone primeiro -- o SOM",
    "  deixou de comer o clique do modal de reinicio/desligar.",
    "",
    "- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`",
    "  sha256 `3c9f44e6f2c32502fd7fec43932d4c5414cb343aed8248745e293d00bffd173e`;",
    "  `usr/bin/girotron` sha256",
    "  `29fbd8948b8d47079a446ec0a8590d3297550a05665748e9f440b78528870cd7`;",
    "  `usr/etc/rc.local` 109963 B `10bf8f898e462fd3…` (intacto);",
    "  `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.",
    "- Ensaio S23: `test-results/s23-6.png` (seis resolucoes), `s23-14.png`",
    "  (1366x768 escolhida), `s23-16.png` (IMPLANTAR + modal de reinicio),",
    "  `s23-20.png` (cancelar repoe o BOOT.CFG). Ensaio S24: `s24-1.png` (SOM e",
    "  icone de reiniciar/desligar em caixas separadas).",
]


def main():
    with DOC.open("rb") as handle:
        data = handle.read()
    if b"Ronda s (2026-12-20b)" in data:
        print("ja' existe; nada a fazer")
        return 0
    text = "\r\n".join(LINES) + "\r\n"
    with DOC.open("ab") as handle:
        handle.write(text.encode("utf-8"))
    print("acrescentado a", DOC)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())