"""Mostra o conteudo do BOOT.CFG de uma imagem GiroTron."""
import importlib.util
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location(
    "rg", PROJECT / "_tools" / "replace_girotron_ramroot.py")
RG = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RG)


def dump(path):
    with open(path, "rb") as stream:
        volume = RG.read_volume(stream)
        boot_config = RG.locate_boot_config(stream, volume)
        contents = RG.read_at(
            stream,
            boot_config["extent"] * RG.BLOCK_SIZE,
            boot_config["size"],
        )
    print(f"== {path} ({len(contents)} bytes)")
    print(contents.decode("latin-1").replace("\x00", ""))
    print()


if __name__ == "__main__":
    for argument in sys.argv[1:]:
        dump(argument)