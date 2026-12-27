"""Mostra o texto do BOOT.CFG (bloco 'multiboot') dentro de uma imagem GiroTron."""
import sys


def printable_runs(data):
    runs = []
    current = []
    for byte in data:
        if 32 <= byte < 127:
            current.append(chr(byte))
        else:
            if len(current) >= 4:
                runs.append("".join(current))
            current = []
    if len(current) >= 4:
        runs.append("".join(current))
    return runs


def show(path):
    with open(path, "rb") as handle:
        data = handle.read(4 * 1024 * 1024)
    marker = data.find(b"multiboot")
    print(f"== {path}")
    print(f"   multiboot at offset {marker}")
    if marker < 0:
        for line in printable_runs(data[:65536])[:10]:
            print("   |", line)
        return
    window = data[max(0, marker - 2048):marker + 3072]
    for line in printable_runs(window):
        if line.startswith(("menu=", "multiboot", "/kernel", "vesa")):
            print("   >", line)
    print()


if __name__ == "__main__":
    for argument in sys.argv[1:]:
        show(argument)