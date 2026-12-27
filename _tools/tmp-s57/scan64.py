#!/usr/bin/env python3
"""S57 (2026-12-25): varre a RAM-root da imagem a procura de ELF 64 bits ou
referencias a 64 bits na linhagem (pedido do operador: "verifique nos modulos
que compoem a linhagem atual para nao haver linhas de comando 64 bits").

Uso: python scan64.py <root.mfs> [relatorio.txt]

Le todos os ficheiros da arvore MFS:
  - ELF: classe (1=32 bits, 2=64 bits) e maquina (3=i386, 62=x86-64);
  - texto: linhas com marcas de 64 bits (x86_64, amd64, lib64, ld-linux...);
  - scripts: shebang (interprete) e o que o script chama.
Nao altera nada: so' le.
"""
import importlib.util
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
spec = importlib.util.spec_from_file_location(
    "rr", str(TOOLS / "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

S_IFDIR = 0o040000
S_IFREG = 0o100000
MARCAS = (b"x86_64", b"x86-64", b"amd64", b"lib64", b"ld-linux",
          b"ELF64", b"LP64", b"64-bit", b"64 bits", b"64bits")
MAX_TEXTO = 200000


def tipo(mode):
    if mode & S_IFDIR:
        return "dir"
    if mode & S_IFREG:
        return "reg"
    return "outro"


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    mfs = Path(sys.argv[1])
    rel = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    out = []

    def w(line=""):
        out.append(line)
        print(line)

    f = open(mfs, "rb")
    sb = rr.read_super(f)
    w("RAM-root: %s (%d bytes, bloco %d)" % (mfs, mfs.stat().st_size,
                                             sb["block_size"]))
    elf = {"32": 0, "64": 0, "outro": 0}
    elf64 = []
    elf_outro = []
    texto64 = []
    dirs = 0
    ficheiros = 0
    vistos = {}

    def walk(ino, caminho):
        nonlocal dirs, ficheiros
        inode = rr.read_inode(f, sb, ino)
        if tipo(inode["mode"]) == "dir":
            dirs += 1
            for filho, nome in rr.list_dir(f, sb, inode):
                walk(filho, (caminho + "/" + nome) if caminho != "/" else
                     "/" + nome)
            return
        ficheiros += 1
        if ino in vistos:
            return
        vistos[ino] = True
        dados = rr.read_file(f, sb, inode)
        if dados[:4] == b"\x7fELF" and len(dados) >= 20:
            classe = dados[4]
            maquina = struct.unpack_from("<H", dados, 18)[0]
            if classe == 1 and maquina == 3:
                elf["32"] += 1
            elif classe == 2 or maquina == 62:
                elf["64"] += 1
                elf64.append((caminho, classe, maquina, len(dados)))
            else:
                elf["outro"] += 1
                elf_outro.append((caminho, classe, maquina, len(dados)))
            return
        if len(dados) == 0 or len(dados) > MAX_TEXTO:
            return
        if b"\0" in dados[:4096]:
            return
        baixo = dados.lower()
        achados = [m.decode() for m in MARCAS if m.lower() in baixo]
        if achados:
            texto64.append((caminho, achados, len(dados)))

    walk(rr.ROOT_INO, "/")
    w("")
    w("diretorios %d, ficheiros %d" % (dirs, ficheiros))
    w("ELF 32 bits i386 : %d" % elf["32"])
    w("ELF 64 bits      : %d" % elf["64"])
    w("ELF de outro tipo: %d" % elf["outro"])
    for caminho, classe, maquina, tam in elf64:
        w("  !! ELF64 %s classe=%d maquina=%d %d B" %
          (caminho, classe, maquina, tam))
    for caminho, classe, maquina, tam in elf_outro:
        w("  ?? ELF %s classe=%d maquina=%d %d B" %
          (caminho, classe, maquina, tam))
    w("")
    w("ficheiros de texto com marcas de 64 bits: %d" % len(texto64))
    for caminho, achados, tam in texto64:
        w("  %s (%d B): %s" % (caminho, tam, ", ".join(achados)))
    w("")
    w("VEREDICTO: %s" % ("OK: nenhum ELF 64 bits na RAM-root"
                         if elf["64"] == 0 and elf["outro"] == 0 else
                         "ATENCAO: ha ELF que nao e' i386 32 bits"))
    if rel is not None:
        rel.write_text("\n".join(out) + "\n", encoding="utf-8")
    f.close()
    return 0 if elf["64"] == 0 and elf["outro"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
