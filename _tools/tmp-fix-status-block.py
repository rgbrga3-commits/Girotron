#!/usr/bin/env python3
"""Move o bloco Status (inserido dentro do comentario do main) para o fim."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

start_marker = "/* ---------------- Gerenciador de Status (letra 'S') ------------------- */"
end_marker = "        status_refresh(window);\n}\n"
start = data.find(start_marker)
if start < 0:
    raise SystemExit("marcador de inicio nao encontrado")
end = data.find(end_marker, start)
if end < 0:
    raise SystemExit("marcador de fim nao encontrado")
end += len(end_marker)
block = data[start:end]
print("bloco com", len(block), "caracteres, linhas", block.count("\n"))
# retira do sitio errado (inclui a quebra de linha seguinte, se existir)
rest = data[:start] + data[end:]
if rest[start:start+1] == "\n":
    rest = rest[:start] + rest[start+1:]
# anexa no fim (apos os helpers, fim do ficheiro)
if not rest.endswith("\n"):
    rest += "\n"
rest += "\n" + block
open(PATH, "wb").write(rest.encode("utf-8"))
print("movido para o fim; total linhas:", rest.count("\n"))
