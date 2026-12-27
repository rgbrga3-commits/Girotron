#!/usr/bin/env python3
"""S54F (2026-12-25): a correccao do `SYSTEM: denied request 53` -- uma linha
no /etc/system.conf da imagem (SEM tocar em codigo).

Medido (S53b-S54e, ver _tools/S44-DIAGNOSTICO-REDE.md sec. 19/20):
  * o `denied 53` (SYS_EXIT) NAO e' do netinit nem do driver nem do inet
    (inet=163879, rtl8169=163877 nos ensaios; o denied vinha de outro
    endpoint, 131xxx);
  * e' o FILHO da sonda de volumes do desktop
    (`minix/commands/girotron/girotron_desktop.c`: `eolite_diag_start()` faz
    `fork()` e o filho chama `_exit(0)` no fim de `eolite_diag_child()`,
    linha 5664).  O `/usr/bin/girotron` e' ligado com o libsys (tem
    `sef_exit` como `_exit` por `__weak_alias`), e' arrancado pelo `rc.local`
    (arvore do `init`), logo o filho tem o `priv` do `init` = `USER_PRIV_ID`
    (`include/minix/priv.h:18` com `ROOT_USR_PROC_NR = INIT_PROC_NR`,
    `com.h:73`) -- e no /etc/system.conf da imagem o `service init` tem
    `system NONE;`, ou seja mascara de kernel calls = 0.  `_exit(0)` ->
    `sef_exit` -> `sys_exit` -> ECALLDENIED -> "denied request 53" + o
    `printf("Warning: system service %%d couldn't exit")` (que no filho do
    desktop vai para o stdout com buffer: nunca apareceu) + `for(;;) {}`.

Correccao: dar ao `service init` as basic kernel calls (`system BASIC;`).
Nao ha codigo novo e o `priv` dos filhos do init (sh, rc.local, desktop e os
filhos do desktop, devmand) passa a poder chamar `SYS_EXIT`.

Uso:
    python tmp-s54f-conf-fix.py --test   -> downloads/tmp-s54f-test.img
        imagem de ENSAIO: /etc/system.conf corrigido + rc.local com o bloco
        controlado (drv so', depois inet + hostaddr SEM kill).  Tem de dar
        denied=0 nas duas fases.
    python tmp-s54f-conf-fix.py --final  -> downloads/girotron-...-model.img
        a ENTREGAVEL: so' o /etc/system.conf corrigido (rc.local do repo).
        Copia .img.s53-bak antes.
"""
import importlib.util
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
TMP = TOOLS / "tmp-s54"
TMP.mkdir(exist_ok=True)

CONF_OLD = "\tsystem\tNONE;\t\t# No kernel calls allowed\n"
CONF_NEW = ("\tsystem\tBASIC;\t\t# GT-S54F: era NONE.  O priv do init e' o\n"
            "\t\t\t\t# USER_PRIV_ID que os filhos do init (sh, rc.local,\n"
            "\t\t\t\t# /usr/bin/girotron e os filhos dele, devmand) herdam:\n"
            "\t\t\t\t# com NONE, qualquer exit() de um servico SEF nessa\n"
            "\t\t\t\t# arvore dava `SYSTEM: denied request 53` + for(;;).\n")


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def load_img_module():
    spec = importlib.util.spec_from_file_location("s54img", str(TOOLS / "tmp-s54-img.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def build(out, with_block):
    py = sys.executable
    rr = str(TOOLS / "Patch-GiroTron-RamRootFile.py")
    mm = str(TOOLS / "Patch-GiroTron-MemoryModule.py")
    r = [TMP / ("froot%d.mfs" % i) for i in range(1, 5)]
    steps = [[py, mm, "--extract", str(BASE), str(r[0])]]
    # 1. /etc/system.conf: system NONE -> BASIC no service init
    conf = TMP / "system.conf.dump"
    steps.append([py, rr, "--dump", str(r[0]), "etc/system.conf", str(conf)])
    for code in [run(s) for s in steps]:
        if code != 0:
            return code
    text = conf.read_text()
    n = text.count(CONF_OLD)
    if n != 1:
        print("FALHA: esperava 1 `system NONE;` no system.conf, achei %d" % n)
        return 1
    new_conf = TMP / "system.conf.s54f"
    new_conf.write_bytes(text.replace(CONF_OLD, CONF_NEW).encode("utf-8"))
    print("system.conf: `service init` system NONE -> BASIC")
    steps = [[py, rr, "--replace", str(r[0]), "etc/system.conf",
              str(new_conf), str(r[1])]]
    nxt = r[1]
    if with_block:
        img = load_img_module()
        rc_text = img.SOURCE_RC.read_text()
        anchor = (
            '    if [ "$girotron_vga_ui" = "yes" ]; then\n'
            '        boot_status "GiroTron: interface reduzida em VGA texto; VBE desativado"\n'
            '    else\n'
            '        launch_desktop &\n'
            '    fi\n'
        )
        index = rc_text.find(anchor)
        if index < 0:
            print("nao encontrei o arranque do desktop no rc.local")
            return 1
        index += len(anchor)
        rc = TMP / "rc-s54f.local"
        rc.write_bytes((rc_text[:index] + img.BLOCK.replace("__CONT__", img.CONT) +
                        rc_text[index:]).encode("utf-8"))
        steps.append([py, rr, "--replace", str(nxt), "usr/etc/rc.local",
                      str(rc), str(r[2])])
        nxt = r[2]
    steps.append([py, mm, "--replace", str(BASE), str(nxt), str(out)])
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem:", out, out.stat().st_size, "bytes")
    return 0


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "--test"
    if mode == "--test":
        return build(TOOLS / "downloads/tmp-s54f-test.img", True)
    if mode == "--final":
        bak = BASE.with_suffix(".img.s53-bak")
        if not bak.exists():
            shutil.copy2(BASE, bak)
            print("copia de seguranca:", bak)
        out = TMP / "final-s54f.img"
        code = build(out, False)
        if code != 0:
            return code
        shutil.copy2(out, BASE)
        print("entregavel substituida:", BASE)
        return 0
    print("uso: tmp-s54f-conf-fix.py --test | --final")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
