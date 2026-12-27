"""Procura no despejo de RAM os textos publicados nesta ronda (estados e sonda)."""
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/ram-eolita.bin"
data = open(path, "rb").read()
print("tamanho:", len(data))
needles = [
    b"desativado (a pedido: icone de rede / netinit)",
    b"desativado (falta /etc/girotron-ai-kernel-test)",
    b"desativado (a pedido: icone de som)",
    b"ativo (hdaudio",
    b"SO' registos",
    b"so' registos de /var/run",
    b"== FIM DA SONDA",
    b"SONDA GIROTRON",
    b"  som ",
    b"  net ",
    b"  ia  ",
]
for needle in needles:
    print("%-52s %d" % (needle.decode("latin-1"), data.count(needle)))

# Mostra as linhas do relatorio que falam de som/net/ia, se estiverem na RAM.
for marker in (b"== ESTADOS DOS SERVICOS", b"  som "):
    start = data.find(marker)
    if start >= 0:
        chunk = data[start:start + 900]
        text = chunk.decode("latin-1", "replace")
        printable = "".join(c if 32 <= ord(c) < 127 or c == "\n" else "." for c in text)
        print("\n--- %r @%d ---" % (marker, start))
        print(printable[:900])