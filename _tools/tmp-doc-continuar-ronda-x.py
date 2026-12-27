#!/usr/bin/env python3
"""Acrescenta a "Ronda x" (2026-12-21) ao CONTINUAR-PROJETO.md (CRLF)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "CONTINUAR-PROJETO.md"

LINES = [
    "",
    "## Ronda x (2026-12-21): senha de arranque no LBA 2 (`senha` no shell e no",
    "console, confirmacao antes da interface) e trava do OHCI (kbd + rato)",
    "",
    "Detalhe, testes e hashes em `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.27.",
    "",
    "- **Senha**: registo de 512 B no **LBA 2** do disco fixo (3..8 e USB como",
    "  alternativa): `GTPASS01` + versao/kdf/iteracoes + salt(16) + hash(32) +",
    "  CRC32. Comando `senha <senha>` (e `senha limpar`) no **shell** e no",
    "  **console**; repetir gera novo salt/hash e reescreve o LBA. O monitor",
    "  (`girotron_pass_record`, BOOT 99236 B) anuncia o registo no arranque.",
    "- **Confirmacao antes da interface**: `password_lock_init()` le o registo;",
    "  como o `ahci` sobe depois do desktop, fica pendente com o ecra neutro",
    "  \"a verificar o disco (senha)...\" e `password_lock_poll()` repete 1x/s",
    "  (desiste aos 60 s). Com registo: ecra \"GIROTRON - SENHA\" (teclado so' no",
    "  campo, rato so' move o cursor, penalizacao nas tentativas erradas); senha",
    "  certa liberta a interface.",
    "- **OHCI kbd+rato**: `transfer_lock` (sem 1) no `struct ohci_controller`,",
    "  tomado em `ohci_run` e libertado em `out:` -- a tabela periodica do HCCA e'",
    "  unica e `ohci_periodic_list_link` zera-a; sem a trava o teclado e o rato",
    "  apagavam o ED um do outro (`interrupt transfer failed ... cc=8`).",
    "  `service/usbd` reconstruido (`69f1a7ee...`).",
    "",
    "- 156 OK nas 6 suites; `tmp-test-pass-crypto.py` -> `crypto: OK` (SHA-256,",
    "  KDF e CRC32 iguais a hashlib/zlib); `Verify-GiroTron-Final-Image.sh` -> OK.",
    "- Ensaios S41/S43: `s41-1.png` splash, `s41-4.png` ecra de bloqueio,",
    "  `s41-6.png` \"SENHA INCORRECTA (1)\", `s41-7.png` interface libertada com",
    "  `girotron`.",
    "- Imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`",
    "  sha256 `38932f46c9de4a67e8e7df69b54bcb5eedf1218ce67da3f6774a0d9d9ce0a8c5`;",
    "  `usr/bin/girotron` 774480 B `6c4ce2ec…`; `service/usbd` 197418 B",
    "  `69f1a7ee…`; `BOOT` 99236 B; `rc.local` 108945 B `59a01fed…`.",
]


def main():
    with DOC.open("rb") as handle:
        data = handle.read()
    if b"Ronda x (2026-12-21)" in data:
        print("ja' existe; nada a fazer")
        return 0
    text = "\r\n".join(LINES) + "\r\n"
    with DOC.open("ab") as handle:
        handle.write(text.encode("utf-8"))
    print("acrescentado a", DOC)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())