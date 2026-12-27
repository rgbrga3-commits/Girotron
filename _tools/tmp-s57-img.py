#!/usr/bin/env python3
"""S57 (2026-12-25): imagem com o indicador USB/NET do desktop corrigido.

Sintoma do operador: depois de `rede`/`inet` o "USB" do topo piscava
amarelo/cinza (em vez de ficar amarelo e o "NET" mostrar o estado).

Causa (girotron_desktop.c, refresh_started_indicators): o
`access("/var/run/girotron-usbd.started")` era feito em TODAS as iteracoes do
ciclo (20 Hz); com o VFS ocupado pelo netinit (service up/down, `hostaddr`
preso 20 s por candidato, registos) um `stat` falhado punha o indicador em
cinza num frame e amarelo no seguinte.

Correccao (GT-S57): marcadores de /var/run lidos no maximo 1 vez por segundo;
`usbd_started_seen` PEGAJOSO (o marcador e' criado uma vez pelo rc.local e
nunca removido); `inet_started_seen` precisa de 2 falhas seguidas.

Entra nesta imagem (por cima da S56, sha 9341d28c...):
  1. `usr/bin/girotron` novo (construido da arvore /root/minix-src com o
     objdir /root/obj.i386 e o wrapper _tools/tmp-s57/nbmake-i386-src; a
     linhagem que produziu o binario da imagem: 770 788 B md5 b168beb9...).
     O novo tem 771 016 B md5 a4bf82af... (ELF i386 estatico).
  2. `etc/girotron-netinit` com a prova de conectividade (GT-S57): no ensaio
     S57 o log dizia "CONFIGURADO ip=10.0.2.15 internet=nao" e
     "conectividade: nao (gw=desconhecido)" porque o `netstat -rn` nao existe
     nesta imagem (nem /sbin nem /usr/bin) e o ping ao endereco publico so'
     era feito depois do ping ao gateway.  Agora, sem gateway, tenta-se o
     endereco publico com /sbin/ping (8.8.8.8 x2, 1.1.1.1).
  Continuam da S56 (no base): `service/rtl8169` com rasto,
  `usr/etc/rc.local` com espera limitada, `etc/system.conf.d/rtl8169`
  (ipc ... vfs + uid 0).

Uso: python tmp-s57-img.py [--build|--final]
"""
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
TMP = TOOLS / "tmp-s57"
TMP.mkdir(exist_ok=True)

# O binario novo do desktop (construido no WSL; copiado para _tools/tmp-s57)
GIROTRON_NEW = TMP / "girotron-s57"
WSL_BIN = "/root/obj.i386/minix/commands/girotron/girotron"
# GT-S57 no netinit: sem gateway conhecido (nao ha netstat na imagem) tenta-se
# o endereco publico com /sbin/ping -- ver o comentario no script.
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def wsl_path(win_path):
    """Converte C:\\x\\y em /mnt/c/x/y (o WSL usa /mnt/<letra>)."""
    text = str(win_path).replace("\\", "/")
    return "/mnt/%s%s" % (text[0].lower(), text[2:])


def fetch_binary():
    """Copia o girotron construido no WSL para _tools/tmp-s57/girotron-s57."""
    if GIROTRON_NEW.exists():
        GIROTRON_NEW.unlink()
    result = subprocess.run(
        ["wsl", "-e", "bash", "-c", "cp %s %s" % (WSL_BIN,
                                                  wsl_path(GIROTRON_NEW))],
        capture_output=True, text=True)
    if result.returncode != 0 or not GIROTRON_NEW.exists():
        print("FALHA a copiar o binario do WSL:",
              result.returncode, result.stderr)
        return 1
    print("binario novo:", GIROTRON_NEW, GIROTRON_NEW.stat().st_size, "bytes")
    return 0


def build(out):
    py = sys.executable
    rr = str(TOOLS / "Patch-GiroTron-RamRootFile.py")
    mm = str(TOOLS / "Patch-GiroTron-MemoryModule.py")
    if not GIROTRON_NEW.exists() and fetch_binary() != 0:
        return 1
    r = [TMP / ("sroot%d.mfs" % i) for i in range(1, 5)]
    if run([py, mm, "--extract", str(BASE), str(r[0])]) != 0:
        return 1
    steps = [
        [py, rr, "--replace", str(r[0]), "usr/bin/girotron",
         str(GIROTRON_NEW), str(r[1])],
        [py, rr, "--replace", str(r[1]), "etc/girotron-netinit",
         str(NETINIT), str(r[2])],
        [py, mm, "--replace", str(BASE), str(r[2]), str(out)],
    ]
    for step in steps:
        if run(step) != 0:
            return 1
    print("imagem:", out, out.stat().st_size, "bytes")
    return 0


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "--build"
    if mode == "--build":
        return build(TMP / "final-s57.img")
    if mode == "--final":
        bak = BASE.with_suffix(".img.s56-bak")
        if not bak.exists():
            shutil.copy2(BASE, bak)
            print("copia de seguranca:", bak)
        out = TMP / "final-s57.img"
        if build(out) != 0:
            return 1
        shutil.copy2(out, BASE)
        print("entregavel substituida:", BASE)
        return 0
    print("uso: tmp-s57-img.py [--build|--final]")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
