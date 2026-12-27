#!/usr/bin/env python3
"""Acrescenta a "Ronda t" (2026-12-20c) ao CONTINUAR-PROJETO.md (CRLF).

Uso: python3 _tools/tmp-doc-continuar-ronda-t.py
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "CONTINUAR-PROJETO.md"

LINES = [
    "",
    "## Ronda t (2026-12-20c): lentidao ao montar as particoes do HD -- rede",
    "so' a pedido, hdaudio fora do boot e log do devmand limitado",
    "",
    "Sonda do operador (14:37) + relato de lentidao. Detalhe completo, testes e",
    "hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.23. Resumo:",
    "",
    "- **Rede**: o `/etc/girotron-netinit` recusa qualquer execucao sem",
    "  `GIROTRON_NET_REQUEST=1` (marca que so' o `net_activate()` do desktop",
    "  poe: comando `inet`/`rede` no console, botao INET do modal de drivers ou",
    "  APLICAR do modal de internet). Sem marca escreve",
    "  `DESATIVADA (a pedido: inet/rede no console)` e sai.",
    "- **rc.local** (autorizado pelo operador): `girotron_start_hdaudio` ->",
    "  `girotron_prepare_audio` (so' /desktop/sons, WAV e atalho /sons; sem",
    "  MAKEDEV nem `service up /service/hdaudio`) e o bloco `girotron_net_auto`",
    "  removido. Novo sha de referencia do `usr/etc/rc.local`: 108945 B,",
    "  `59a01fedc684f697…` (era 109963 B / `10bf8f89…`). O",
    "  `_tools/Make-Llama2Image.sh` passou a instala-lo.",
    "- **devmand**: `--verbose` passou a opcional (`GIROTRON_DEVMAND_VERBOSE=1`)",
    "  e o log roda para `.1` acima de 1 MiB -- o ficheiro chegava a 41 MB em",
    "  ~2 min (uma linha por handle_event) e essa escrita no MFS atrasava tudo.",
    "",
    "- Ensaios: 142 OK nas suites do desktop/rede/devmand; `Verify-GiroTron-",
    "  Final-Image.sh` -> VERIFICACAO: OK; S26 (`test-results/s26-1.png`) com o",
    "  icone SOM amarelo (sem /dev/audio) e, no despejo da RAM: marcador",
    "  `GiroTron: rede a pedido (inet/rede no console; nada no arranque)`,",
    "  zero linhas `== rede (pos-desktop): ...`, zero `HDAudio ativo` e",
    "  `diag: scan /dev (discos) 0 ms` / `diag: total 0 ms`.",
    "- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`",
    "  sha256 `210eef1e7bba939636ec27fac523e8753d9333f7a4f1fc98fe36d63caac01125`;",
    "  `usr/bin/girotron` sha256 `ac1f4d4c…`.",
]


def main():
    with DOC.open("rb") as handle:
        data = handle.read()
    if b"Ronda t (2026-12-20c)" in data:
        print("ja' existe; nada a fazer")
        return 0
    text = "\r\n".join(LINES) + "\r\n"
    with DOC.open("ab") as handle:
        handle.write(text.encode("utf-8"))
    print("acrescentado a", DOC)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())