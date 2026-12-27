#!/usr/bin/env python3
"""Acrescenta a "Ronda u" (2026-12-20d) ao CONTINUAR-PROJETO.md (CRLF)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "CONTINUAR-PROJETO.md"

LINES = [
    "",
    "## Ronda u (2026-12-20d): `inet` sem driver e rato lento, montagem lenta,",
    "atalhos que travam e painel do monitor sem gravar",
    "",
    "Detalhe, testes e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.24.",
    "",
    "- **`inet`/rato**: o `girotron-netinit` deixou de montar o procfs",
    "  (`service up procfs` + `mount -t procfs` + `sleep`) e de esperar 5x1 s;",
    "  tenta os drivers por ordem `rtl8169 e1000 rtl8139 virtio_net` com tecto de",
    "  **4 s** cada (era 12) e o inet com **8 s** (era 15); `bounded` faz",
    "  TERM+KILL sem o segundo de espera. O VFS/RS sao servidores unicos -- era",
    "  isso que deixava o rato lento durante o comando.",
    "- **montagem das particoes**: a sonda de volumes passou a **uma** ronda",
    "  automatica (`EOLITE_DIAG_RETRIES 1`); as seguintes so' a pedido",
    "  (abrir o Eolita / F5).",
    "- **atalhos do ambiente de trabalho**: o `desktop_icons_rescan()` saiu do",
    "  ciclo de 2 s (travava o rato e, quando o `opendir` falhava, zerava a lista",
    "  -- o \"poe e tira\"). Agora: 10 s por diferenca de ticks, sem zerar a lista",
    "  quando o `opendir` falha, refeito no fim da sonda de volumes e no",
    "  `eolite_drop()`; registo `ambiente: N icone(s) em /desktop` quando muda.",
    "- **painel do monitor (registo persistente)**: `video_bootcfg_scan_iso()`",
    "  procura a assinatura `CD001` nos primeiros 256 KiB e o `base` do volume",
    "  passa a ser somado a todas as leituras/escritas do `BOOT.CFG`",
    "  (`video_bootcfg_locate(fd, base, ...)`, `video_bootcfg_write()`, backup e",
    "  reposicao no mesmo volume).",
    "",
    "- 146 OK nas 6 suites; `Verify-GiroTron-Final-Image.sh` -> OK; ensaios S27..S31",
    "  (o icone `sons` aparece em `test-results/s31-2.png` depois da sonda).",
    "- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`",
    "  sha256 `8e4f00d7d65de6273d295e7703962f3219aa9630d6ac2c5d4875b45f52869ae4`;",
    "  `usr/bin/girotron` sha256 `e9e32af7…` (761268 B); `rc.local` 108945 B",
    "  `59a01fed…`.",
]


def main():
    with DOC.open("rb") as handle:
        data = handle.read()
    if b"Ronda u (2026-12-20d)" in data:
        print("ja' existe; nada a fazer")
        return 0
    text = "\r\n".join(LINES) + "\r\n"
    with DOC.open("ab") as handle:
        handle.write(text.encode("utf-8"))
    print("acrescentado a", DOC)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())