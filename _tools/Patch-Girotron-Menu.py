#!/usr/bin/env python3
"""Corrige a numeracao do menu de arranque GiroTron numa copia da imagem.

Problema (sonda de 2026-11-28): no BOOT.CFG gravado as entradas estao
numeradas 1,3,4,5,6,2 e a entrada **5 e o EHCI** e a **6 e o xHCI**. O
utilizador escolhe "opcao 5 (xHCI)" e arranca com o EHCI -- e o `default=1`
gasta o `timeout=10` a arrancar o modo auto.

Este utilitario renumera as seis linhas pela **posicao fisica** (que e como o
monitor numera: o digito em `menu=N - ...` e apenas texto), poe `default=5`
(1-based no ficheiro -> quinta linha = `USB forcado xHCI`) e `timeout=60` para
o menu esperar pela tecla/numero sem ficar preso se ninguem tocar.

Sao substituicoes de bytes do mesmo comprimento ("10" -> "60"), pelo que o tamanho do
BOOT.CFG nao muda e o registo do ISO9660 nao precisa de ser corrigido.

Uso:
    python3 Patch-Girotron-Menu.py entrada.img saida.img [default]

`default` (1..6) escolhe a linha que arranca quando o `timeout=60` chega ao
fim; por omissao 5 (USB forcado xHCI). Com `default=1` a imagem arranca no
modo GiroTron VBE (desktop a cores desde o primeiro frame, sem o HCD/usbd no
caminho do arranque).
"""
import shutil
import sys
from pathlib import Path

# (rotulo da linha, numero que ela deve mostrar) -- a ordem e a posicao
# fisica no BOOT.CFG, que e como o monitor numera as opcoes.
LABELS = (
    (b"GiroTron (VBE; HDC USB auto 0xDA)", 1),
    (b"USB forcado UHCI", 2),
    (b"USB forcado OHCI", 3),
    (b"USB forcado EHCI", 4),
    (b"USB forcado xHCI", 5),
    (b"Shell MINIX", 6),
)


def renumber_menus(data):
    """Reescreve o digito de cada `menu=N - rotulo` pela posicao da linha.

    `parsebootconf()` (bootmenu.c) guarda o texto depois de `menu=` tal e qual;
    o numero que o utilizador ve e a posicao da linha, nao o digito escrito.
    """
    for label, number in LABELS:
        marker = b" - " + label
        if data.count(marker) != 1:
            raise SystemExit(
                "Patch-Girotron-Menu: esperava 1x {!r}, encontrei {}".format(
                    marker, data.count(marker)))
        marker_index = data.index(marker)
        start = data.rfind(b"menu=", 0, marker_index)
        if start < 0:
            raise SystemExit(
                "Patch-Girotron-Menu: {!r} sem menu= antes".format(label))
        digit = start + len(b"menu=")
        if marker_index - digit != 1:
            raise SystemExit(
                "Patch-Girotron-Menu: {!r} com numero de mais de um digito"
                .format(label))
        if not data[digit:digit + 1].isdigit():
            raise SystemExit(
                "Patch-Girotron-Menu: {!r} sem digito depois de menu="
                .format(label))
        data[digit] = ord("0") + number


def main():
    if len(sys.argv) not in (3, 4):
        raise SystemExit(__doc__)
    default_entry = 5
    if len(sys.argv) == 4:
        try:
            default_entry = int(sys.argv[3])
        except ValueError:
            raise SystemExit("Patch-Girotron-Menu: default tem de ser 1..6")
        if default_entry < 1 or default_entry > 6:
            raise SystemExit("Patch-Girotron-Menu: default tem de ser 1..6")
    source = Path(sys.argv[1])
    output = Path(sys.argv[2])
    if source.resolve() == output.resolve():
        raise SystemExit("Patch-Girotron-Menu: recusa escrever na origem")

    shutil.copyfile(source, output)
    data = bytearray(output.read_bytes())

    # Renumera pela posicao: 1 = GiroTron, ..., 5 = xHCI, 6 = Shell.
    renumber_menus(data)

    # default=5 -> quinta linha do ficheiro = "USB forcado xHCI" (1-based).
    # Por POSICAO: o build passa por replace_girotron_ramroot, que reescreve o
    # registo do BOOT.CFG e repoe `default=1` (e o fim de linha pode ser \r\n).
    marker = b"default="
    # A palavra aparece 21x na imagem (outros binarios); o do BOOT.CFG e o
    # ultimo antes da primeira linha `menu=`.
    menu_marker = b"menu=1 - GiroTron"
    if data.count(menu_marker) != 1:
        raise SystemExit("Patch-Girotron-Menu: esperava 1x {!r}, encontrei {}"
                         .format(menu_marker, data.count(menu_marker)))
    menu_index = data.index(menu_marker)
    if marker not in data[:menu_index]:
        raise SystemExit("Patch-Girotron-Menu: 'default=' nao aparece antes "
                         "do menu")
    index = data.rindex(marker, 0, menu_index) + len(marker)
    if not data[index:index + 1].isdigit():
        raise SystemExit("Patch-Girotron-Menu: default= sem digito")
    data[index] = ord("0") + default_entry

    # timeout=60: o monitor mostra o menu, aceita a tecla/numero e, se ninguem
    # tocar no teclado em 60 s, arranca o `default` (a quinta linha, o xHCI).
    # Antes estava `timeout=0` (arranque imediato: o menu aparecia e sumia) e
    # na origem `timeout=10` (pouco tempo para ler seis opcoes com um teclado
    # USB que so responde quando se prime). Mesmo comprimento: "10" -> "60".
    for old in (b"timeout=10\n", b"timeout=0 \n"):
        if data.count(old) == 1:
            index = data.index(old)
            data[index:index + len(old)] = b"timeout=60\n"
            break
    else:
        if data.count(b"timeout=60\n") != 1:
            raise SystemExit("Patch-Girotron-Menu: nao encontrei timeout= a "
                             "trocar")

    output.write_bytes(bytes(data))
    print("menu renumerado 1..6; default={} ({}); timeout=60 (espera "
          "tecla/numero); output: {}".format(
              default_entry, LABELS[default_entry - 1][0].decode(), output))


if __name__ == "__main__":
    main()
