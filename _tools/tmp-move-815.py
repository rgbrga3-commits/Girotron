"""Move o bloco §8.15 para o fim do inventario (ficou dentro da nota REGRA MASTER)."""
from pathlib import Path

path = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md")
text = path.read_text(encoding="utf-8")
start = text.index("## 8.15 ")
end = text.index("- **rede a pedido**")
block = text[start:end].rstrip("\n")
text = text[:start] + text[end:]
text = text.rstrip("\n") + "\n\n" + block + "\n"
text = text.replace("\r\n", "\n").replace("\n", "\r\n")
path.write_text(text, encoding="utf-8", newline="")
print("§8.15 movido para o fim; linhas:", text.count("\n"))