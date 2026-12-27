"""Acrescenta S14 e F15 ao registo append-only do PROCEDIMENTO-GERAL.md."""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\PROCEDIMENTO-GERAL.md")

text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")

s14 = (
    "| `S14` | 2026-12-18 | **Sonda como binario independente `/usr/bin/sonda`** "
    "(`minix/commands/girotron_sonda`): so' le `/var/run` (linhas regulares, "
    "`O_RDONLY|O_NONBLOCK`, FIFO so' por `stat`), copia pelo fim para "
    "`girotron-clipboard.txt` (tmp+rename) e imprime um excerto de 900 B. O "
    "console passa a fazer `fork`+`execl(\"/usr/bin/sonda\")` com a saida no "
    "ficheiro do slot e recolha por `waitpid(WNOHANG)`; o Gerenciador de Status "
    "grava `/var/run/girotron-status.log` (`status_log_write`), que a sonda "
    "copia | imagem `girotron-15b-llama2-final-menu7-model.img` "
    "`1e79d232…` (`sonda` `a7f33543…` 204686 B, `girotron` `e3699e65…` 720987 B, "
    "`usbd` `6af521c5…`, `rc.local` da base `10bf8f89…`); 69 testes OK; "
    "`Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`; QEMU perfil HP "
    "(`tmp-qemu-sonda-run.sh`): relogio da barra a andar, dock->Terminal->`sonda` "
    "por HMP `sendkey`, RAM com `SONDA GIROTRON  Fri Dec 18 14:32:34 2026` e "
    "`== FIM DA SONDA (so' registos de /var/run; …)` (ver §8.14 do inventario) |\n"
)
anchor_s13 = "| `S13` | 2026-12-17 |"
start = text.find(anchor_s13)
assert start != -1, "linha S13 nao encontrada"
end = text.find("\n", start) + 1
text = text[:end] + s14 + text[end:]

f15 = (
    "| `F15` | 2026-12-18 | Conduzir o dock do Eolita por `QMP input-send-event` "
    "(setas `right`) | o `meta_l` e o TAB chegaram, mas 6x `right` nao mudaram "
    "a letra do submenu (fica em G); o mesmo QEMU com `HMP sendkey right` muda "
    "G->A->E->M->P->S->T como esperado | no QEMU sem janela usar **HMP "
    "`sendkey`** (`_tools/tmp-hmp.py`), 2-3 s entre teclas (TCG lento); o QMP "
    "fica para `screendump`/`pmemsave` (`_tools/tmp-scrdump.py`, "
    "`_tools/tmp-dump-ram.py`) |\n"
)
anchor_f14 = "| `F14` | 2026-11-29 |"
start = text.find(anchor_f14)
assert start != -1, "linha F14 nao encontrada"
end = text.find("\n", start) + 1
text = text[:end] + f15 + text[end:]

if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("PROCEDIMENTO-GERAL.md: S14 e F15 acrescentados")