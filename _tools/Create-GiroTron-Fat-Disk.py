"""Cria um disco de teste MBR + FAT32 (para o Eolita montar no QEMU).

O `Create-GiroTron-USB-Test-Disk.py` cria o formato HDC do projeto; este cria
um disco **normal** (MBR com uma particao FAT32 LBA, tipo 0x0C), que e o que o
Eolita deve montar como "HD".

Uso:
    python3 _tools/Create-GiroTron-Fat-Disk.py <saida.img> [tamanho_MiB] [rotulo]

Requer `mkfs.vfat` (dosfstools) no PATH.
"""

import shutil
import struct
import subprocess
import sys
from pathlib import Path

SECTOR = 512


def write_mbr(path, size_bytes, start_lba, sectors):
    mbr = bytearray(SECTOR)
    entry = 446
    mbr[entry + 0] = 0x00                  # nao arrancavel
    mbr[entry + 1:entry + 4] = b"\xfe\xff\xff"
    mbr[entry + 4] = 0x0C                  # FAT32 LBA
    mbr[entry + 5:entry + 8] = b"\xfe\xff\xff"
    struct.pack_into("<II", mbr, entry + 8, start_lba, sectors)
    mbr[510:512] = b"\x55\xaa"
    with path.open("r+b") as disk:
        disk.seek(0)
        disk.write(mbr)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    target = Path(argv[1])
    mebibytes = int(argv[2]) if len(argv) > 2 else 64
    label = argv[3] if len(argv) > 3 else "GIROTEST"
    if shutil.which("mkfs.vfat") is None:
        print("mkfs.vfat nao encontrado (instale dosfstools)")
        return 1
    size_bytes = mebibytes * 1024 * 1024
    start_lba = 2048
    sectors = size_bytes // SECTOR - start_lba - 1
    with target.open("wb") as disk:
        disk.truncate(size_bytes)
    write_mbr(target, size_bytes, start_lba, sectors)
    result = subprocess.run(
        ["mkfs.vfat", "-F", "32", "-n", label,
         "--offset=%d" % start_lba, str(target)],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    sys.stdout.write(result.stdout.decode("latin-1"))
    if result.returncode != 0:
        print("mkfs.vfat falhou (exit %d)" % result.returncode)
        return 1
    print("criado: %s (%d MiB, particao FAT32 em LBA %d)"
          % (target, mebibytes, start_lba))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
