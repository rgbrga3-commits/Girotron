#!/usr/bin/env python3
"""Plano de publicacao do projecto GiroTron no GitHub.

Calcula que ficheiros entram no repositorio (o GitHub recusa ficheiros com
mais de 100 MB e o projecto tem ~44 GB de imagens, RAM-disks e capturas) e
escreve o bloco de exclusoes do .gitignore.

Uso: python3 _tools/tmp-upload-plan.py [--write-gitignore]
"""
import os
import sys

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Directorios que ficam de fora por inteiro (artefactos de build/teste).
DIRS_FORA = [
    "_tools/downloads",      # imagens .img de 396 MB
    "_tools/models",         # modelos TinyChat/stories (116 MB)
    "_tools/test-results",   # 10 GB de capturas .ppm e logs de teste
    "_tools/tmp",            # 1,7 GB de ensaios antigos
    "__pycache__",
    "_tools/__pycache__",
    "_tools/tests/__pycache__",
]

# Extensoes que nunca entram (binarios grandes e artefactos).
EXT_FORA = {
    ".mfs", ".img", ".ppm", ".bin", ".o", ".a", ".pyc", ".iso",
}

# Tamanho maximo por ficheiro (MB): acima disto fica listado no .gitignore.
LIMITE_MB = 2.0


def excluido_por_dir(rel):
    rel = rel.replace(os.sep, "/")
    for d in DIRS_FORA:
        if rel == d or rel.startswith(d + "/") or ("/" + d + "/") in ("/" + rel):
            return True
    return False


def main():
    incluir, por_tamanho, total_inc, total_exc = [], [], 0, 0
    for base, dirs, ficheiros in os.walk(RAIZ):
        rel_base = os.path.relpath(base, RAIZ).replace(os.sep, "/")
        if rel_base == ".":
            rel_base = ""
        dirs[:] = [d for d in dirs
                   if not excluido_por_dir((rel_base + "/" + d).lstrip("/"))]
        for nome in ficheiros:
            caminho = os.path.join(base, nome)
            rel = (rel_base + "/" + nome).lstrip("/")
            try:
                tamanho = os.path.getsize(caminho)
            except OSError:
                continue
            if os.path.splitext(nome)[1].lower() in EXT_FORA:
                total_exc += tamanho
                continue
            if tamanho > LIMITE_MB * 1024 * 1024:
                por_tamanho.append((tamanho, rel))
                total_exc += tamanho
                continue
            incluir.append(rel)
            total_inc += tamanho
    por_tamanho.sort(reverse=True)
    print("incluidos: %d ficheiros, %.1f MB" % (len(incluir), total_inc / 1048576.0))
    print("excluidos: %d ficheiros grandes, %.1f MB" % (len(por_tamanho), total_exc / 1048576.0))
    print("excluidos por directorio/extensao: %.1f MB" % (total_exc / 1048576.0))
    print("\nmaiores excluidos por tamanho:")
    for tamanho, rel in por_tamanho[:15]:
        print("  %7.1f MB  %s" % (tamanho / 1048576.0, rel.encode("ascii", "backslashreplace").decode("ascii")))
    if "--write-gitignore" in sys.argv:
        bloco = [rel for _, rel in por_tamanho]
        with open(os.path.join(RAIZ, ".gitignore"), "a", encoding="utf-8") as f:
            f.write("\n".join(bloco) + "\n")
        print("\n.gitignore actualizado com %d linhas" % len(por_tamanho))


if __name__ == "__main__":
    main()
