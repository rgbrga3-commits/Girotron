"""Conta os pixels diferentes entre duas capturas PPM com as mesmas dimensoes."""
import sys

from tmp_ppm_stats import load


def diff(path_a, path_b):
    _, width_a, height_a, pixels_a = load(path_a)
    _, width_b, height_b, pixels_b = load(path_b)
    if (width_a, height_a) != (width_b, height_b):
        print("dimensoes diferentes")
        return
    total = width_a * height_a
    changed = 0
    for offset in range(0, total * 3, 3):
        if pixels_a[offset:offset + 3] != pixels_b[offset:offset + 3]:
            changed += 1
    print(f"{path_a.split(chr(92))[-1].split('/')[-1]} vs "
          f"{path_b.split(chr(92))[-1].split('/')[-1]}: "
          f"{changed} de {total} pixels diferentes ({changed / total * 100:.2f}%)")


if __name__ == "__main__":
    diff(sys.argv[1], sys.argv[2])