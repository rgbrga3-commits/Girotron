#!/usr/bin/env python3
"""Acrescenta a seccao 8.23 (rede a pedido, hdaudio fora do boot, devmand) ao
inventario.

Uso: python3 _tools/tmp-doc-append-s26.py
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"

TEXT = """

## 8.23 Lentidao ao montar as particoes do HD: rede so' a pedido, hdaudio fora do boot e log do devmand limitado (2026-12-20c)

Sonda do operador (2026-12-20 14:37) e relato: "lentidao ao montar as particoes
do HD logo apos iniciar a interface"; pedido expresso: "se houver ativacao de
internet, remover da inicializacao automatica -- deve iniciar so' via comando no
console ou no shell".

### O que a sonda mostrou

* `== rede (pos-desktop) ==` em `/var/run/girotron-net.log` (~72 s depois do
  desktop) e `girotron-net.status = SEM-DRIVER`: a rede correu no arranque sem
  ninguem a pedir; o `/etc/girotron-netinit` faz `service up procfs`,
  `mount -t procfs` e `cat /proc/pci`, e o MFS/VFS do MINIX e' um servidor
  unico -- essa I/O coincide com a montagem das particoes do HD.
* `hdaudio ativo: 1002:1308 ... ha 2m37s` (= no arranque) e `som ausente`: o
  `/service/hdaudio` subia no boot (`girotron_start_hdaudio` no fim do
  `start_pci_service` do rc.local) e o MAKEDEV deixava `/dev/audio` e
  `/dev/mixer` criados sem driver.
* `devmand-debug.log` com **41 MB** e a crescer a cada segundo (o devmand
  corria com `--verbose`, uma linha por `handle_event`): escrita continua no
  MFS, ao lado da montagem das particoes.

### Correcoes

1. **Rede so' a pedido** (2 ficheiros):
   * `/etc/girotron-netinit` (`minix/releasetools/girotron-netinit.sh`) recusa
     qualquer execucao sem `GIROTRON_NET_REQUEST=1` (desktop) ou
     `GIROTRON_NET_TEST=1` (teste manual sem teclado): escreve
     `DESATIVADA (a pedido: inet/rede no console)` e sai 0 -- nem lock nem
     `service up` nenhum.
   * `net_activate()` (`girotron_desktop.c`) faz
     `setenv("GIROTRON_NET_REQUEST", "1", 1)` antes do
     `execl("/bin/sh", "sh", "/etc/girotron-netinit")`. Os tres caminhos de
     pedido (comando `inet`/`rede` no console, botao INET do modal de drivers e
     APLICAR do modal de internet) passam todos por aqui.
2. **`rc.local` (autorizado pelo operador, 2026-12-20)** em
   `minix/releasetools/girotron-15b-rc.local`:
   * `girotron_start_hdaudio` -> `girotron_prepare_audio`: deixa de fazer
     MAKEDEV e `service up /service/hdaudio`; fica so' a pasta
     `/desktop/sons`, o WAV de abertura e o atalho `/sons`. O som continua a
     arrancar A PEDIDO (`som_activate`).
   * o bloco `girotron_net_auto` foi REMOVIDO: no arranque nada corre a rede
     (nem se le a variavel); fica o marcador
     `GiroTron: rede a pedido (inet/rede no console; nada no arranque)`.
   * novo tamanho/sha de referencia: **108945 B /
     `59a01fedc684f697d2783a07421936d7221c1998b0369ffe3c67d3952723f30d`**
     (o resto do ficheiro e' byte-a-byte o da `eolita-noscan`; nada de mounts
     nem de servicos de disco foi tocado).
   * `_tools/Make-Llama2Image.sh` passou a instalar este `usr/etc/rc.local`
     (passo novo, com comentario a citar a autorizacao).
3. **Log do devmand** (`minix/releasetools/girotron-devmand-run.sh`):
   * `--verbose` passou a ser opcional (`GIROTRON_DEVMAND_VERBOSE=1`); o modo
     normal so' registra erro/aviso (foi o verbose que enchia 41 MB);
   * o registo roda para `.1` quando ja' passa de 1 MiB, antes do
     `exec >>"$log"` (depois do exec o descritor apontaria para o ficheiro
     antigo).

### Testes

* `test_girotron_netinit.py`: +2 contratos (recusa sem pedido; o gate vem
  antes do lock e do `# 1. driver`) e os testes existentes passam a correr com
  `GIROTRON_NET_REQUEST=1`;
* `test_girotron_devmand_supervisor.py`: +2 (verbose opcional/tecto; rotacao
  acima de 1 MiB);
* `test_girotron_eolita_ui.py`: +2 (`net_activate` marca o pedido antes do
  execl; o arranque publica a rede como "desativado");
* **142 OK** nas 6 suites do desktop/rede/devmand; `_tools/Verify-GiroTron-
  Final-Image.sh` -> `VERIFICACAO: OK` (0 FALHOU).
* Ensaio S26 (imagem final, perfil do alvo): `test-results/s26-1.png` com a
  interface completa e o icone SOM **amarelo** (sem `/dev/audio`, porque o
  hdaudio ja' nao sobe no boot). No despejo da RAM do convidado (QMP
  `pmemsave`):
  * `GiroTron: rede a pedido (inet/rede no console; nada no arranque)` (novo);
  * `rede automatica pedida` = 0 ocorrencias e nenhuma linha
    `== rede (pos-desktop): ...` com data (so' a string dentro do script);
  * `HDAudio ativo` / `iniciando HDAudio` = 0; o estado publicado e'
    `som ausente`;
  * `handle_event` so' aparece em simbolos do devmand e em 2 linhas do log
    (USB interface added) -- o verbose deixou de escrever por evento;
  * `diag: scan /dev (discos) 0 ms, fontes=2`, `diag: censo /dev 0 ms`,
    `diag: total 0 ms` -- a montagem das particoes passou a ser instantanea
    (na sonda do operador: 16 ms + 33/50 ms por particao).

Nota: o rc.local mantem a mensagem informativa
`GiroTron: rede a cargo do desktop (ver /var/run/girotron-net.log)` no bloco do
`ai_netd` (no do `ai_netd`) -- e' apenas texto: quem liga a rede e' o desktop, a
pedido.

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `210eef1e7bba939636ec27fac523e8753d9333f7a4f1fc98fe36d63caac01125`;
* `usr/bin/girotron` sha256
  `ac1f4d4c16047f0d119db519ffef8072741dbdf29e168e36c7b80520ae411080`;
* `usr/etc/rc.local` 108945 B / `59a01fed...`; `service/usbd`
  `6af521c5...`; `KERNEL`/`MOD09_VM` iguais a' base; `BOOT` 97916 B (menu 7).
"""


def main():
    text = DOC.read_text(encoding="utf-8")
    if "## 8.23" in text:
        print("ja' existe")
        return 0
    DOC.write_text(text.rstrip("\n") + "\n" + TEXT, encoding="utf-8",
                   newline="\n")
    print("8.23 acrescentado")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())