"""Acrescenta S15 ao registo append-only do PROCEDIMENTO-GERAL.md."""
from pathlib import Path

path = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/PROCEDIMENTO-GERAL.md")
text = path.read_text(encoding="utf-8")

row = (
    "| `S15` | 2026-12-18 | **Eolita: rotulo \"Buscar\" + borda de foco no campo de "
    "pesquisa (tecla `g`) + `EOLITE_HINTS_GAP`=40** (o contentor de unidades acaba "
    "acima das teclas do fundo) e **estados iniciais de som/rede/IA publicados pelo "
    "desktop** (`status_publish_once`/`idle_status_publish`, `O_EXCL`, sem arrancar "
    "servico nenhum, a sonda fica intocada) | imagem `girotron-15b-llama2-final-menu7-model.img` "
    "`59f247c3…` (`girotron` `774db518…` 721124 B; `sonda` `a7f33543…`, `usbd` `6af521c5…`, "
    "`rc.local` `10bf8f89…` inalterados); 82 testes OK (9 novos em "
    "`test_girotron_eolita_ui.py`, uiG alinhado ao netinit sem `-label`); Verify OK "
    "(0 FALHOU); QEMU perfil HP: `el-105.png` (Eolita com \"Buscar\"), `el-110.png` "
    "(borda azul com `g`), `el-152.png` (sonda); RAM: `som ativo`, `net off "
    "[desativado (a pedido: icone de rede / netinit)]`, `ia off [desativado (falta "
    "/etc/girotron-ai-kernel-test)]`. `girotron-usb.request` e `girotron-pci.lock` "
    "continuam ausentes: sao transitorios do `rc.local` (FIFO consumido + `rm -f`; "
    "`mkdir`/`rmdir` do lock) — nao e' avaria (ver §8.15 do inventario) |\n"
)

lines = text.split("\n")
index = next(i for i, line in enumerate(lines) if line.startswith("| `S14` |"))
lines.insert(index + 1, row.rstrip("\n"))
path.write_text("\n".join(lines), encoding="utf-8", newline="")
print("S15 acrescentado na linha", index + 2)