#!/usr/bin/env python3
"""Acrescenta a "Ronda v" (2026-12-20e) ao CONTINUAR-PROJETO.md (CRLF)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "CONTINUAR-PROJETO.md"

LINES = [
    "",
    "## Ronda v (2026-12-20e): sonda de volumes a pedido, registo persistente do",
    "modo de video (LBA 1) e o auto (opcao 1) do boot",
    "",
    "Detalhe, testes e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.25.",
    "",
    "- **Lentidao do HD / sonda a pedido**: `eolite_diag_child` deixou de abrir,",
    "  montar e medir (espaco livre) as particoes do HD no arranque e nas rondas",
    "  de fundo. Sem `eolite_diag_full` (F5) e sem `eolite_diag_target` (a",
    "  unidade clicada), faz apenas o recenseamento de nomes (`/dev` + tabela de",
    "  particoes, ~16 ms) e anuncia as unidades em `src|`. O **botao esquerdo",
    "  numa unidade** do Eolita chama `eolite_diag_request(device)` -- so' essa e'",
    "  aberta/montada/medida. Resumo: `N a pedido (clique/F5)`.",
    "- **Registo persistente do modo de video**: `video_record_write()` grava no",
    "  **LBA 1** do disco fixo (AHCI, `/dev/c0d0`..) `\"GTVESA01\"` + largura +",
    "  altura + bpp + soma (so' se o MBR tiver 55AA e a 1a particao comecar em",
    "  LBA >= 2). O monitor (`boot2.c`: `girotron_vesa_record()`) le o LBA 1 dos",
    "  discos 0x80..0x83 e `vbe_override_set()` (vbe.c) faz o modo do registo",
    "  mandar sobre o `vesa` do BOOT.CFG; backup e reposicao no cancelar.",
    "- **Auto (opcao 1) do boot**: era `vesa on`; o modo automatico caia em",
    "  800x600 e o framebuffer do GiroTron recusa-o (`aguardando framebuffer ...",
    "  errno 22` -- ensaio S32) e a interface nao abria. `tmp-menu7-patch.py`",
    "  passa a gerar a opcao 1 com `vesa 1024x768x32` (linha do mesmo tamanho),",
    "  com `girotron_usb_controller=ehci+ohci`.",
    "",
    "- 149 OK nas 6 suites; `Verify-GiroTron-Final-Image.sh` -> OK; ensaios S32",
    "  (registo lido; 800x600 nao abre) e S33 (1024x768x32 abre: `s33-2.png`).",
    "- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`",
    "  sha256 `640b6cf6a86ff95f232971f7e48dc0a4f32908d660dc6890c68d687dd74dbd20`;",
    "  `usr/bin/girotron` 765555 B `c5ce947f…`; `BOOT` 98796 B; `rc.local`",
    "  108945 B `59a01fed…`.",
]


def main():
    with DOC.open("rb") as handle:
        data = handle.read()
    if b"Ronda v (2026-12-20e)" in data:
        print("ja' existe; nada a fazer")
        return 0
    text = "\r\n".join(LINES) + "\r\n"
    with DOC.open("ab") as handle:
        handle.write(text.encode("utf-8"))
    print("acrescentado a", DOC)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())