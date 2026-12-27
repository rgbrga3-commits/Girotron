#!/usr/bin/env python3
"""S52 (2026-12-25): `system EXIT;` nos .conf dos servicos da rede.

Entra na imagem entregavel:

  bin/service                  <- /bin/service reconstruido no WSL (non-PAE)
                                  com `{ "EXIT", SYS_EXIT }` no system_tab[]
                                  (parse.c, GT-S49).  O da imagem NAO tinha:
                                  no ensaio S52 (25-12 13:36) dizia
                                  "service: warning: do_system: ignoring
                                  unknown call 'EXIT' at
                                  /etc/system.conf.d/rtl8169:10".
  etc/system.conf              service inet  + system EXIT;
  etc/system.conf.d/rtl8169    EXIT no `system`
  etc/system.conf.d/e1000      idem
  etc/system.conf.d/rtl8139    idem
  etc/system.conf.d/virtio_net idem

Os .conf vem de `_tools/tmp-s52-conf.py` (le a RAM-root do S51).  Sem o bit
EXIT na mascara o `panic()` do driver (`_exit(1)` -> sef_exit -> sys_exit) e'
NEGADO pelo kernel: e' o "SYSTEM: denied request 53 from <endpoint>" que
sobra em cada `rede` (1 por netinit; laboratorio S50 `from 163887`, S51
`from 163916`, S52 `from 163899`).

Guarda a imagem anterior em `.img.s52-bak`.
"""
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
BASE = T / "downloads/girotron-15b-llama2-final-menu7-model.img"
BAK = T / "downloads/girotron-15b-llama2-final-menu7-model.img.s52-bak"
TMP = T / "tmp-s52"
FILES = [
    ("bin/service", TMP / "service"),
    ("etc/system.conf", TMP / "system.conf"),
    ("etc/system.conf.d/rtl8169", TMP / "system.conf.d.rtl8169"),
    ("etc/system.conf.d/e1000", TMP / "system.conf.d.e1000"),
    ("etc/system.conf.d/rtl8139", TMP / "system.conf.d.rtl8139"),
    ("etc/system.conf.d/virtio_net", TMP / "system.conf.d.virtio_net"),
]
NEW = TMP / "final-s52.img"


def run(step):
    print(">", " ".join(str(s) for s in step[1:4]))
    r = subprocess.run(step, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr, file=sys.stderr)
    return r.returncode


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    py = sys.executable
    for _, src in FILES:
        if not src.exists():
            print("falta", src, file=sys.stderr)
            return 1
    if not BAK.exists():
        shutil.copy2(BASE, BAK)
        print("backup:", BAK, sha256(BAK))
    prev = TMP / "i0.mfs"
    steps = [[py, str(T / "Patch-GiroTron-MemoryModule.py"), "--extract",
              str(BASE), str(prev)]]
    for i, (name, src) in enumerate(FILES, 1):
        dst = TMP / ("i%d.mfs" % i)
        steps.append([py, str(T / "Patch-GiroTron-RamRootFile.py"), "--replace",
                      str(TMP / ("i%d.mfs" % (i - 1))), name, str(src), str(dst)])
    steps.append([py, str(T / "Patch-GiroTron-MemoryModule.py"), "--replace",
                  str(BASE), str(TMP / ("i%d.mfs" % len(FILES))), str(NEW)])
    for s in steps:
        if run(s) != 0:
            return 1
    shutil.copy2(NEW, BASE)
    for name, src in FILES:
        print("%-30s %d bytes %s" % (name, src.stat().st_size, sha256(src)))
    print("imagem entregavel actualizada:", BASE, BASE.stat().st_size,
          "bytes", sha256(BASE))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
