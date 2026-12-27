"""Normaliza uma linha do arch_smp.c para o contexto que o patch do projeto espera.

O `minix-3.3.0-smp-ap-boot-stages.patch` (hunk #4) espera a forma de duas linhas
com casts `vir_bytes`, introduzida pelo patch PAE (`minix-3.3.0-pae-i386.patch`).
Numa arvore nao-PAE `vir_bytes` e `phys_bytes` sao ambos 32-bit, pelo que a troca
de cast e semanticamente equivalente.

Uso: python3 tmp_normalize_arch_smp.py <caminho-do-arch_smp.c>
"""
import sys

OTHERS = ("phys_bytes",)

OLD = "phys_copy((phys_bytes) &__ap_id, __ap_id_phys, sizeof(__ap_id));"
NEW = ("phys_copy((vir_bytes)&__ap_id, (vir_bytes)__ap_id_phys,\n"
       "\t\t\tsizeof(__ap_id));")


def main(path):
    with open(path, "r", encoding="utf-8", errors="surrogateescape") as handle:
        text = handle.read()
    if NEW in text:
        print("ja normalizado")
        return 0
    if OLD not in text:
        print("padrao nao encontrado")
        return 1
    with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
        handle.write(text.replace(OLD, NEW, 1))
    print("normalizado")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1]))