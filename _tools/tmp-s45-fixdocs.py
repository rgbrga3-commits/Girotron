#!/usr/bin/env python3
"""S45: actualiza os hashes nos diarios (netinit 23 909 B e imagem final) e
acrescenta a nota do bloco PCI restaurado (test_girotron_net_pci.py)."""
import pathlib

R = pathlib.Path(__file__).resolve().parent.parent
SUBS = [
    ("5521c77542490b0bab8f35deaa1913eb2aa50b4b8775c214451435437815b682",
     "924caa619cb03711c7e1e13717a50a8e6dd363637f99be0fd0a1a45115075e96"),
    ("23 570 B", "23 909 B"),
    ("8c1869b9fffe7b725678b8a3ccb2168bac92a49961029c4024309518e7ddf9d8",
     "e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26"),
    ("6c2a82c6c5caa9c7e4af3347d023e07e71fe5bfeaed17546cf32081b263d3f5e",
     "e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26"),
]
FILES = ["CONTINUAR-PROJETO.md", "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md",
         "USB-ERROS-E-RESOLUCOES.md", "_tools/S44-DIAGNOSTICO-REDE.md"]
for name in FILES:
    p = R / name
    data = p.read_bytes()
    total = 0
    for a, b in SUBS:
        total += data.count(a.encode("ascii"))
        data = data.replace(a.encode("ascii"), b.encode("ascii"))
    p.write_bytes(data)
    print(name, total)

NOTA = (
    "\n### Nota S45: o bloco PCI (`drv=`) restaurado\n"
    "A primeira reescrita do netinit trocou a variavel do `while read -r pci_id "
    "pci_driver` de `drv` para `inv`, e o `_tools/tests/test_girotron_net_pci.py` "
    "(que extrai esse bloco tal e qual) passou a falhar em 4 testes. Bloco "
    "reposto na forma original (`drv=` / `while read -r pci_id pci_driver; do` / "
    "`done </etc/girotron-net-pci`); o `drv` lembrado em "
    "`/var/run/girotron-net.driver` guarda-se em `inv_drv` e repoe-se se o "
    "inventario nao casar. Verificado a parte, com caminhos POSIX "
    "(`_tools/tmp-s45-pci-probe.py`): 4/4 (rtl8169, e1000, vazio, virtio_net). "
    "No Windows as 3 falhas do teste oficial sao do `sh` do Git Bash com "
    "caminhos `C:\\...` (o ficheiro original falha exactamente o mesmo).\n"
)
p = R / "_tools/S44-DIAGNOSTICO-REDE.md"
data = p.read_text(encoding="utf-8")
if "Nota S45: o bloco PCI" not in data:
    p.write_text(data.rstrip("\n") + "\n" + NOTA, encoding="utf-8", newline="")
    print("nota PCI acrescentada")
