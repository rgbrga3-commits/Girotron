#!/usr/bin/env python3
"""Acrescenta a seccao 8.27 (senha no LBA 2 + trava do OHCI kbd/mouse)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"

TEXT1 = """

## 8.27 Senha de arranque no LBA 2 (shell/console `senha`), confirmacao antes da interface e trava do OHCI para kbd+rato (2026-12-21)

Pedido do operador:
1. "faca uma verificacao no boot: se for encontrado um segundo LBA com
   assinatura de senha, peca que confirme a senha; a senha deve ser definida na
   interface via shell, comando `senha <senha>`, e tambem no console com a
   mesma sintaxe; toda vez que repetir o comando, uma nova senha e' injetada no
   segundo LBA disponivel, com fallback para disco USB (futuramente corrigido
   para gravar em USB)";
2. "corrija tambem para ter mais redundancia e compatibilidade entre kbdmux e
   mousemux: a emulacao esta muito instavel e piora quando teclado e rato estao
   juntos disputando o emulador USB/PS2".

### (1) Registo da senha no LBA 2 do disco fixo

- `pass_devices[]`: `/dev/c0d0..c0d3`, `/dev/c1d0`, `/dev/c1d1`, `/dev/c2d0`,
  `/dev/c3d0` e, no fim, os USB `/dev/usb_disk0..3`, `/dev/usb_disk`.
- `pass_record_find()`: exige MBR `55 AA` e 1a particao a comecar **depois** do
  LBA candidato (LBA 2; se nao estiver livre, 3..8). Escreve 1 sector de 512 B.
- Formato (little-endian): `0..7 "GTPASS01"`, `8` versao 1, `9` kdf 1 (SHA-256
  iterado), `10..11` iteracoes (1000), `12..27` salt (16 B), `28..59` hash
  (32 B), `60..63` CRC32 dos bytes 0..59, resto zeros. **A senha nunca e'
  gravada em claro**; o salt vem de tempo/pid (nao ha' RNG criptografico).
- `senha <senha nova>`:
  * no **shell** (`shell_builtin_run`, eco `$ senha ******`) e no **console**
    (`CONSOLE_TOOL_SENHA` em `console_tool_recognise` -> `tool_password`),
    mesma sintaxe;
  * repetir o comando gera novo salt/hash e reescreve o mesmo LBA;
    `senha limpar` (ou `senha -`) apaga o registo; `senha` sem argumentos
    mostra a ajuda.
- Verificacao no **arranque**:
  * o monitor (`boot2.c`, `girotron_pass_record()`) le o LBA 2..8 dos discos
    BIOS 0x80..0x83, valida magic + versao + CRC32 e escreve no ecra
    `GiroTron: registo de senha presente (disco 0x.., LBA N)`. Nao valida a
    senha -- o ecra e a confirmacao sao do desktop;
  * o desktop (`password_lock_init()` depois de `wait_for_desktop_devices()`)
    le o registo. No arranque o `ahci` sobe **depois** do desktop (sonda de
    2026-12-21: primeiro frame 03:29:00, `ahci ativo` ~10 s depois): enquanto
    nenhum disco abrir, a verificacao fica **pendente** e mostra-se o ecra
    neutro "GIROTRON / a verificar o disco (senha)..."; `password_lock_poll()`
    repete a leitura 1x/s no ciclo (desiste aos 60 s, fail-open);
  * com registo valido: ecra de bloqueio "GIROTRON - SENHA" (senha mascarada
    com `*`, ENTER confirma, Backspace apaga, ESC limpa, tentativas erradas
    com penalizacao `sleep(n)` ate' 5 s). Com o bloqueio ativo o teclado so'
    alimenta o campo e o rato so' move o cursor (`handle_key`,
    `process_mouse_events`); atalhos, modais e janelas ficam retidos;
  * senha certa -> `pass_lock_active = 0` e a interface e' liberada
    (`senha: aceita; interface liberada`).
- Limites: e' um **PIN de arranque** (o sector e' legivel/reescrito por outro
  SO; nao cifra dados). Recuperacao: `senha limpar`, ou apagar o LBA 2. Clonar
  o disco leva o registo.
"""

TEXT2 = """
### (2) OHCI: teclado e rato USB a disputar a tabela periodica do HCCA

Causa (ohci.c): `ohci_periodic_list_link()` **zera os 32 slots** da tabela
periodica do HCCA e aponta-os ao ED da transferencia em curso; o teclado e o
rato USB tem cada um o seu device thread e os seus URBs de interrupcao. Sem
serializacao, um device thread apagava o ED do outro a meio -> os erros da
sonda: `OHCI: interrupt transfer failed timeout=0 halted=1 cc=8` e
`USB_HID: interrupt URB failed (status=-32)`.

Correcao (`ohci.c`): novo `hcd_lock *transfer_lock` no `struct ohci_controller`
(`ddekit_sem_init(1)` em `ohci_init`, `ddekit_sem_deinit` no cleanup); `ohci_run`
toma a trava antes de tocar no ED/HCCA e liberta-a em `out:` (os 4 retornos
passaram a `result = ...; goto out;`). Fica uma transferencia de cada vez no
controlador -- cobre tambem o `done_head` e o estado da HCD, que sao do
controlador. `service/usbd` reconstruido (`_tools/tmp-build-usbd.sh`).

### Testes

* **156 OK** nas 6 suites (8 novos: registo no LBA 2 + fallback USB, hash sem
  texto em claro, comando `senha` no shell e no console, bloqueio antes da
  interface, pendente/poll/splash, monitor anuncia o registo, trava do OHCI).
* `_tools/tmp-test-pass-crypto.py`: compara o SHA-256, o KDF iterado e o CRC32
  do C com hashlib/zlib do Python -> `crypto: OK`. (Durante o ensaio faltava a
  constante `0x84c87814` na tabela K do SHA-256 -- corrigido.)
* `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`.

### Ensaios no QEMU

* S41/S43 (disco 0 = imagem; disco 1 = disco de teste com MBR, registo VBE no
  LBA 1 e senha `girotron` no LBA 2):
  * `s41-1.png`: ecra neutro "GIROTRON / A VERIFICAR O DISCO (SENHA)..." (o
    disco ainda nao respondia; no log: "senha: disco ainda nao pronto" e
    depois "senha: arranque bloqueado (registo em /dev/c0d1 LBA 2)");
  * `s41-4.png`: ecra de bloqueio "GIROTRON - SENHA";
  * `s41-5.png`/`s41-6.png`: senha errada -> "SENHA INCORRECTA (1)" em vermelho;
  * `s41-7.png`: senha `girotron` + ENTER -> interface do GiroTron libertada.
* Utilitarios de ensaio: `_tools/tmp-make-pass-disk.py` (cria o disco com o
  registo; mesmo KDF/formato) e `_tools/tmp-type-pass.py` (escreve a senha no
  QEMU pelo QMP, `input-send-event`).

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `38932f46c9de4a67e8e7df69b54bcb5eedf1218ce67da3f6774a0d9d9ce0a8c5`;
* `usr/bin/girotron` 774 480 B `6c4ce2ec...`; `service/usbd` 197 418 B
  `69f1a7ee...`; `BOOT` 99 236 B (com `girotron_pass_record`); `rc.local`
  108 945 B `59a01fed...`.
"""


def main():
    text = DOC.read_text(encoding="utf-8")
    if "## 8.27" in text:
        print("ja' existe")
        return 0
    DOC.write_text(text.rstrip("\n") + "\n" + TEXT1 + TEXT2,
                   encoding="utf-8", newline="\n")
    print("8.27 acrescentado")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
