"""Estatisticas rapidas de uma captura PPM (faccao nao-preta e cores dominantes)."""
import sys
from collections import Counter


def load(path):
    with open(path, "rb") as handle:
        data = handle.read()
    index = 0
    tokens = []
    while len(tokens) < 4:
        while data[index:index + 1].isspace():
            index += 1
        if data[index:index + 1] == b"#":
            while data[index:index + 1] not in (b"\n", b""):
                index += 1
            continue
        start = index
        while not data[index:index + 1].isspace():
            index += 1
        tokens.append(data[start:index])
    index += 1
    magic = tokens[0]
    width = int(tokens[1])
    height = int(tokens[2])
    return magic, width, height, data[index:]


def stats(path):
    magic, width, height, pixels = load(path)
    print(f"magic={magic.decode(errors='replace')} {width}x{height}")
    colors = Counter()
    non_black = 0
    sampled = 0
    for y in range(0, height, 2):
        base = y * width * 3
        for x in range(0, width, 2):
            offset = base + x * 3
            r, g, b = pixels[offset], pixels[offset + 1], pixels[offset + 2]
            if r or g or b:
                non_black += 1
            colors[(r // 8 * 8, g // 8 * 8, b // 8 * 8)] += 1
            sampled += 1
    print(f"non_black_fraction={non_black / sampled:.4f}")
    for color, count in colors.most_common(6):
        print(f"  {color}: {count} ({count / sampled * 100:.1f}%)")
    return magic, width, height, pixels


if __name__ == "__main__":
    stats(sys.argv[1])