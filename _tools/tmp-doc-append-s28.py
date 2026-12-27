#!/usr/bin/env python3
"""Acrescenta a seccao 8.24 (inet/rato, montagem, atalhos, registo do monitor).

Uso: python3 _tools/tmp-doc-append-s28.py
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"

TEXT1 = """

## 8.24 Relatorio 2 do PC real: `inet` sem driver e rato lento, montagem lenta, atalhos que travam e painel do monitor sem gravar (2026-12-20d)

Relato do operador:
1. "net esta' SEM-DRIVER e causa lentidao no movimento do mouse apos o comando
   no console";
2. "a montagem das particoes do HD esta' lenta";
3. "adicionar atalhos no desktop trava a emulacao do teclado/mouse e esta'
   bugado colocando e retirando atalhos";
4. "o painel de resolucao do monitor nao consegue gravar ... para manter em
   registos de memoria persistentes".

### (1) `inet` sem driver e rato lento

`/etc/girotron-netinit` fazia, antes de escolher o driver:
`service -c up /service/procfs` + `mkdir /proc` + `mount -t procfs` (duas
tentativas, sem tecto) + `sleep 1` + um laco de 5 x 1 s a esperar pelo
inventario e, sem inventario, **4 x `bounded 12 service -c up`** (ate' 48 s).
Tudo isto e' IPC no RS/VFS -- que no MINIX sao servidores UNICOS, os mesmos que
servem `/dev/mousemux` e `/dev/kbdmux`: o rato fica lento enquanto dura.

Agora:
* **sem procfs** (nem `service up`, nem `mount`, nem `mkdir`) e **sem `sleep`**;
* uma unica leitura de `/proc/pci` quando ele ja' esta' montado, e o
  inventario de uma execucao anterior (`/var/run/girotron-net-pci.log`) e'
  reaproveitado;
* ordem dos candidatos comeca pelo **rtl8169** (Realtek do HP EliteDesk 705 G1);
* **tecto de 4 s por driver** (era 12) e **8 s para o `inet`** (era 15);
* `bounded()` faz TERM+KILL sem o segundo de espera entre eles.
"""

TEXT2 = """
### (2) montagem das particoes do HD

A sonda de volumes repetia automaticamente ate' **3 rondas de 20 s**
(`EOLITE_DIAG_RETRIES`), cada uma abrindo e montando TODAS as particoes
(`open()` + `gfat_mount`/`gntfs_mount`) -- o VFS fica ocupado em cada ronda.
Passou a **uma** ronda automatica; as seguintes so' a pedido (abrir o Eolita /
F5), que e' quando o utilizador esta' a olhar.

### (3) atalhos no ambiente de trabalho

* `desktop_icons_rescan()` (um `opendir` + um `stat` por entrada = IPC no
  VFS/MFS) corria **no ciclo principal a cada 2 s** -- o mesmo ciclo que le o
  teclado e o rato: era o travamento ao arrastar/criar atalhos. Passou a cada
  **10 s** (rede de seguranca) e a lista e' refeita **quando a sonda de volumes
  termina** (e' nessa altura que o rc.local cria `/desktop/sons`) e no
  `eolite_drop()` (arrastar para o fundo).
* A condicao passou a ser por **diferenca de ticks** e nao `% N`: o ciclo pode
  saltar valores de `desktop_idle_ticks` e o modulo nunca dava 0 (foi o que
  deixou a pasta `/desktop/sons` sem icone nos ensaios S27/S28).
* O rescan zerava `desktop_icon_count` **antes** do `opendir`: quando o VFS
  estava ocupado (sonda/montagem a decorrer) a lista ficava vazia e os atalhos
  desapareciam e voltavam -- o "poe e tira". Agora, se o `opendir` falhar,
  mantem-se a lista que ja' estava.

### (4) painel do monitor: gravacao num registo persistente

O `IMPLANTAR` escreve `vesa WxHxBB` na linha `menu=` da entrada 1 do
`BOOT.CFG` (ISO9660). Se o ISO nao comeca no byte 0 do no' (particao com
offset, disco inteiro, outra disposicao), a leitura do sector 16 dava outra
coisa e a gravacao desistia. Agora:

* `video_bootcfg_scan_iso()` procura a assinatura `CD001` nos primeiros
  **256 KiB** e calcula o `base` do volume;
* `video_bootcfg_locate(fd, base, ...)` e `video_bootcfg_write()` somam esse
  `base` a todas as leituras e escritas; o `base` fica em `video_bootcfg_base`
  e no backup (`video_bootcfg_backup_base`), para o cancelar repor no MESMO
  volume;
* `video_bootcfg_open()` tenta primeiro o ISO no inicio do no' (caso normal) e
  so' depois a varredura.

Assim a escolha de resolucao/cor fica gravada no disco (registo persistente) e
o monitor de arranque le-a no arranque seguinte.
"""

TEXT3 = """
### Testes

* **146 OK** nas 6 suites; novos contratos: `netinit` sem procfs/esperas e com
  tecto 4/8 s; rescan por diferenca de ticks (10 s), sem zerar a lista e
  refeito no fim da sonda; `EOLITE_DIAG_RETRIES 1`; `base` no localizador, no
  escritor e no repor.
* `_tools/Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK` (0 FALHOU).

### Ensaios no QEMU (perfil do alvo)

* S27/S28/S29/S30: interface completa em todos; o icone `sons` do ambiente de
  trabalho so' aparecia depois de a sonda de volumes terminar (no QEMU/TCG a
  sonda leva 30-40 s). O registo do proprio desktop provou a sequencia:
  `Eolita: sonda de volumes lancada ... (rc=disco pronto, 6 s)` (20:20:34),
  `sonda 2 fontes ...` (20:21:09) e `ambiente: 1 icone(s) em /desktop`
  (20:21:15) -- ou seja, o rescan no fim da sonda funcionou; as capturas
  anteriores eram simplesmente cedo demais.
* S31 (`test-results/s31-1.png` e `s31-2.png`): captura imediata e captura
  tardia -- a pasta **sons** aparece no ambiente de trabalho na segunda, com o
  SOM amarelo (sem `/dev/audio`, porque o hdaudio ja' nao sobe no boot) e o
  icone de reiniciar/desligar separado.

### Imagem desta ronda

* `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `8e4f00d7d65de6273d295e7703962f3219aa9630d6ac2c5d4875b45f52869ae4`;
* `usr/bin/girotron` 761 268 B, sha256
  `e9e32af761796a062e35fade95c1dea2b81c76a1ed4839182383c65cab14d578`;
* `usr/etc/rc.local` 108945 B / `59a01fed...`; `service/usbd`
  `6af521c5...`; `KERNEL`/`MOD09_VM` iguais a' base; `BOOT` 97916 B (menu 7).
"""


def main():
    text = DOC.read_text(encoding="utf-8")
    if "## 8.24" in text:
        print("ja' existe")
        return 0
    DOC.write_text(text.rstrip("\n") + "\n" + TEXT1 + TEXT2 + TEXT3,
                   encoding="utf-8", newline="\n")
    print("8.24 acrescentado")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())