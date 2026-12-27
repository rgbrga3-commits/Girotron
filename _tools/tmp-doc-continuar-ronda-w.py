#!/usr/bin/env python3
"""Acrescenta a "Ronda w" (2026-12-20f) ao CONTINUAR-PROJETO.md (CRLF)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "CONTINUAR-PROJETO.md"

LINES = [
    "",
    "## Ronda w (2026-12-20f): aceitar 1366x768 e outras resolucoes -- bug da",
    "direccao do ioctl no fb_query",
    "",
    "Detalhe, provas e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.26.",
    "",
    "- **Causa**: o `fb_query()` do desktop montava `FBIOGET_VSCREENINFO` com",
    "  `0x80000000` (IOC_IN, o bit do `_IOW`). Em MINIX `_IOR` e' IOC_OUT =",
    "  `0x40000000`; o servico fb respondia ENOTTY (errno 25) e o desktop caia",
    "  no `FBIOPUT_VSCREENINFO` com 1024x768 fixo -- que o servico so' aceita se",
    "  for o modo do arranque. A 1024x768 funcionava por acidente; a 800x600 (e",
    "  qualquer outro modo) dava `aguardando framebuffer ... errno 22` e a",
    "  interface nunca abria. O fb e o kernel nunca recusaram os modos.",
    "- **Correccao**: `fb_query()` usa IOC_OUT (0x40000000) nos GET; mantem",
    "  IOC_IN como compatibilidade; diagnostico permanente no",
    "  `open_framebuffer()` (etapa + valores); limitacao \"so' 1024x768\" retirada",
    "  do painel e do `vbe_override_set`.",
    "- **Ensaios**: S36 (800x600x32 abre: `s36-1.png`), S37 (1366x768x32: o",
    "  firmware do QEMU nao tem o modo -> fica o 1024x768 do BOOT.CFG:",
    "  `s37-1.png`), S38 (1280x1024x32 abre: `s38-1.png`).",
    "- 150 OK nas 6 suites; `Verify-GiroTron-Final-Image.sh` -> OK.",
    "- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`",
    "  sha256 `a2907dc49fcb431390352088ad853206edf2a04b3fba2adf290ffeb7647653f5`;",
    "  `usr/bin/girotron` 765555 B; `BOOT` 98796 B; `rc.local` 108945 B",
    "  `59a01fed…`.",
]


def main():
    with DOC.open("rb") as handle:
        data = handle.read()
    if b"Ronda w (2026-12-20f)" in data:
        print("ja' existe; nada a fazer")
        return 0
    text = "\r\n".join(LINES) + "\r\n"
    with DOC.open("ab") as handle:
        handle.write(text.encode("utf-8"))
    print("acrescentado a", DOC)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())