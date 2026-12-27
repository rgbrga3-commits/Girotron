#!/usr/bin/env python3
"""Acrescenta opcoes do monitor de arranque (sysenv) a uma entrada do BOOT.CFG.

O monitor de arranque do MINIX entrega as palavras extra da linha de arranque
ao kernel como variaveis de ambiente (`sysenv`). E por ai que o /etc/rc e os
drivers leem `girotron_hdc`, `girotron_usb_experimental`, `ahci`,
`ahci0_devices`, `no_ahci`... Sem tocar no BOOT.CFG nao ha forma de testar estes
interruptores em QEMU, porque o QEMU nao injeta sysenv.

O utilitario escreve sobre uma *copia* da imagem: muda apenas o bloco do
BOOT.CFG e atualiza o tamanho no registo de diretorio do ISO9660 (o layout do
ISO nao se move).

Uso:
    python3 _tools/Set-GiroTron-Boot-Options.py entrada.img saida.img \
        --entry 1 --options "ahci=0"
"""

import argparse
import re
import shutil
import sys
from pathlib import Path

import replace_girotron_ramroot as rr

OPTION_PATTERN = re.compile(rb"^[A-Za-z0-9_.=/,:+-]+$")


def parse_entries(boot_config):
    """Devolve [(numero, inicio, fim)] de cada linha `menu=<n>`."""
    entries = []
    for match in re.finditer(rb"(?m)^menu=([0-9]+)[^\n]*\n", boot_config):
        entries.append((int(match.group(1)), match.start(), match.end()))
    return entries


def patch_boot_config(boot_config, entry_number, options, make_default):
    """Acrescenta (ou substitui) opcoes na linha `menu=<n> - <rotulo>:` do BOOT.CFG.

    No BOOT.CFG do GiroTron o comando de arranque vive na propria linha do
    menu: `menu=1 - GiroTron (...):vesa ...;multiboot /kernel <opcoes>`, pelo
    que as variaveis de sysenv acrescentam-se ao fim dessa linha. Se a opcao
    tiver o mesmo nome de uma que ja existe (por exemplo
    `girotron_usb_controller`), o valor existente e substituido em vez de
    duplicar a variavel -- o kernel le a primeira ocorrencia.
    """
    entries = parse_entries(boot_config)
    if not entries:
        raise ValueError("no menu entry found in BOOT.CFG")
    numbers = [number for number, _start, _end in entries]
    if entry_number not in numbers:
        raise ValueError(
            "menu entry {} not found (entries: {})".format(
                entry_number, ", ".join(str(n) for n in numbers)))

    prefix = "menu={} - ".format(entry_number).encode("ascii")
    for number, start, end in entries:
        if number != entry_number:
            continue
        if not boot_config[start:].startswith(prefix):
            raise ValueError(
                "menu entry {} does not use the `menu=<n> - ` layout".format(
                    entry_number))
        line = boot_config[start:end]
        added = []
        changed = False
        for option in options:
            encoded = option.encode("ascii", "strict")
            if not OPTION_PATTERN.match(encoded):
                raise ValueError("invalid boot option: {}".format(option))
            if encoded in line:
                continue
            name = encoded.split(b"=", 1)[0]
            pattern = re.compile(
                rb"(?<![A-Za-z0-9_.-])" + re.escape(name) + rb"=[^ \n;]*")
            if b"=" in encoded and pattern.search(line):
                line = pattern.sub(encoded, line, count=1)
                changed = True
                continue
            added.append(encoded)
        if added:
            line = (
                line[:len(line) - 1] + b" " + b" ".join(added) +
                line[len(line) - 1:])
            changed = True
        if changed:
            boot_config = boot_config[:start] + line + boot_config[end:]
        break

    if make_default:
        boot_config, count = re.subn(
            rb"(?m)^default=[0-9]+\n",
            "default={}\n".format(entry_number).encode("ascii"), boot_config)
        if count != 1:
            raise ValueError(
                "expected exactly one default= line, found {}".format(count))
    return boot_config


def update_record_size(disk, record, size):
    """Atualiza o tamanho do ficheiro no registo de diretorio do ISO9660."""
    base = record["directory_extent"] * rr.BLOCK_SIZE + record["record_offset"]
    disk.seek(base)
    data = bytearray(disk.read(record["record_length"]))
    if len(data) != record["record_length"]:
        raise ValueError("short read of the BOOT.CFG directory record")
    data[10:14] = size.to_bytes(4, "little")
    data[14:18] = size.to_bytes(4, "big")
def main():
    parser = argparse.ArgumentParser(
        description="Acrescenta sysenv (opcoes de arranque) ao BOOT.CFG de uma "
                    "imagem GiroTron, escrevendo numa copia.")
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--entry", type=int, default=1,
                        help="numero da entrada de menu a alterar")
    parser.add_argument("--options", default="", metavar="LISTA",
                        help='opcoes separadas por virgula ou espaco, '
                             'ex.: "ahci=0" ou "ahci0_devices=0,2"')
    parser.add_argument("--keep-default", action="store_true",
                        help="nao forcar default= para a entrada alterada")
    args = parser.parse_args()

    options = [item for item in re.split(r"[,\s]+", args.options) if item]
    if not options:
        raise SystemExit("Set-GiroTron-Boot-Options: --options vazio")
    if args.source.resolve() == args.output.resolve():
        raise SystemExit("Set-GiroTron-Boot-Options: recusa escrever na origem")

    shutil.copyfile(args.source, args.output)
    try:
        with args.output.open("r+b") as disk:
            volume = rr.read_volume(disk)
            record = rr.locate_boot_config(disk, volume)
            if record["size"] > rr.BLOCK_SIZE:
                raise ValueError("BOOT.CFG is larger than one block")
            disk.seek(record["extent"] * rr.BLOCK_SIZE)
            boot_config = bytearray(disk.read(record["size"]))
            if len(boot_config) != record["size"]:
                raise ValueError("short read of BOOT.CFG")

            patched = patch_boot_config(
                boot_config, args.entry, options, not args.keep_default)
            # O bloco do BOOT.CFG tem folga minima (2044 de 2048 bytes), pelo
            # que as linhas de enchimento que o proprio monitor deixa no fim
            # ("# This space intentionally left blank") pagam as opcoes novas.
            # E o mesmo mecanismo que o replace_girotron_ramroot.py usa para as
            # entradas de controlador USB.
            while (len(patched) > rr.BLOCK_SIZE and
                   rr.MENU_FILLER in patched):
                patched = patched.replace(rr.MENU_FILLER, b"", 1)
            if len(patched) > rr.BLOCK_SIZE:
                raise ValueError(
                    "patched BOOT.CFG does not fit one block ({} bytes)".format(
                        len(patched)))

            disk.seek(record["extent"] * rr.BLOCK_SIZE)
            disk.write(patched)
            if len(patched) != record["size"]:
                update_record_size(disk, record, len(patched))
    except (OSError, ValueError) as error:
        args.output.unlink(missing_ok=True)
        print("Set-GiroTron-Boot-Options: {}".format(error), file=sys.stderr)
        return 1

    print("menu entries after the patch:")
    for number, start, end in parse_entries(bytes(patched)):
        line = bytes(patched[start:end]).rstrip(b"\n").decode("ascii", "replace")
        print("  {}".format(line))
    print("options added to entry {}: {}".format(args.entry, ", ".join(options)))
    print("output: {}".format(args.output))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

    disk.seek(base)
    disk.write(data)
