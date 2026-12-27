#!/usr/bin/env python3
"""S53 (2026-12-25): o kernel diz QUEM pediu o `SYS_EXIT` negado (nome).

So' para DIAGNOSTICO: nao vai para a imagem entregavel.

O que se sabe do "SYSTEM: denied request 53" que sobra em cada `rede`:
  * 53 = SYS_EXIT; o kernel nega em `kernel/system.c:112`;
  * nao e' o `exit()` dos drivers (GT-S48/S50), nem o SIGTERM do `inet`
    (GT-S51), nem a falta do bit EXIT nos .conf (S52: mesmo com `system EXIT;`
    e o `/bin/service` novo, o `denied` manteve-se);
  * so' aparece com `rede`, dentro do `derrubar_driver()` do candidato que
    falha; endpoints vistos: 163887 (S50, p_nr 47), 163916 (S51, p_nr 76),
    163899 (S52 v1, p_nr 59), 163890 (S52 v2, p_nr 50);
  * o arranque sem `rede` nao tem nenhum.

O endpoint nao diz o nome.  Aqui acrescenta-se ao `printf` o `p_name` e o
`p_nr` do proprio processo (o `caller` esta' na mao em
`kernel_call_dispatch`):

    SYSTEM: denied request 53 from 163890 (rtl8169, p_nr 50).

Corre no WSL; depois `nbmake-i386` em minix/kernel e `strip` (o kernel do ISO
e' o ELF sem simbolos).
"""
import shutil
import sys
from pathlib import Path

MARK = "GT-S53"
SRC = Path("/root/minix-nonpae-fix-ps2/minix/kernel/system.c")

OLD = ('\t  printf("SYSTEM: denied request %d from %d.\\n",\n'
       '\t\t\t  call_nr,msg->m_source);\n')
NEW = ('\t  /* %s: so diagnostico -- o endpoint sozinho nao diz quem e.\n'
       '\t   * O `caller` e o processo que fez o pedido: p_name e p_nr\n'
       '\t   * dizem-no sem ambiguidade. */\n'
       '\t  printf("SYSTEM: denied request %%d from %%d (%%s, p_nr %%d).\\n",\n'
       '\t\t\t  call_nr, msg->m_source, caller->p_name, caller->p_nr);\n'
       % MARK)


def main():
    if not SRC.exists():
        print("FALTA", SRC)
        return 1
    text = SRC.read_text()
    if MARK in text:
        print("ja' tem %s: %s" % (MARK, SRC))
        return 0
    n = text.count(OLD)
    if n != 1:
        print("esperava 1 ocorrencia do printf do denied, achei %d" % n)
        return 1
    bak = SRC.with_suffix(".c.orig-s53")
    if not bak.exists():
        shutil.copy2(SRC, bak)
        print("copia de seguranca:", bak)
    SRC.write_text(text.replace(OLD, NEW))
    print("escrito", SRC, SRC.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
