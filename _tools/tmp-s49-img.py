#!/usr/bin/env python3
"""S49 (2026-12-24): e1000 com RCTL.BAM (aceitar broadcast) na imagem.

Entra na imagem entregavel:

  service/e1000   <- e1000 reconstruido no WSL (non-PAE) com
                     `e1000_reg_set(RCTL, MPE | BAM)`
                     (_tools/tmp-s49-e1000-bam-patch.py, marca GT-S49)

Porque: o `e1000.c` nunca ligava `E1000_REG_RCTL_BAM` (bit 15) -- so' MPE --
e o DHCP responde ao DISCOVER com um broadcast (`255.255.255.255:68`).  Sem
BAM a placa (e o modelo e1000 do QEMU) filtra o OFFER antes do anel de RX: o
pcap mostrava os 3 OFFER com checksums validos e o dhcpd ficava em
`Broadcast DHCP DISCOVER` / `Nothing more to do! Starting over...` (ensaio
S49 com `dhcpd -d2`: nenhum pacote recebido).  Os drivers Realtek ja' ligam
`RL_RCR_AB` (`rtl8169.c` rl_rec_mode, `rtl8139.c`), por isso o mesmo
kernel/dhcpd fechava o DHCP com o rtl8139 (S44AG) e nao com o e1000.

NAO entra nesta imagem (tentado e posto de parte no S49):
  - `EXIT` no `system_tab[]` de commands/service/parse.c + `system EXIT;` nos
    .conf (`tmp-s49-service-exit-patch.py`, `tmp-s49-conf.py`): e' INOCUO.
    O `SYS_BASIC_CALLS` de include/minix/com.h JA' inclui `SYS_EXIT` e o RS
    junta as basic calls a mascara de todo o servico dinamico
    (`rs/manager.c: edit_slot`), logo o `denied request 53` nao era falta de
    EXIT no .conf.  Ver _tools/S44-DIAGNOSTICO-REDE.md sec. 14.

Guarda a imagem anterior em .s49-bak.
"""
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
BASE = T / "downloads/girotron-15b-llama2-final-menu7-model.img"
BAK = T / "downloads/girotron-15b-llama2-final-menu7-model.img.s49-bak"
TMP = T / "tmp-s49"
E1000 = TMP / "e1000"
NEW = TMP / "final-s49.img"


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
    if not E1000.exists():
        print("falta", E1000, file=sys.stderr)
        return 1
    if not BAK.exists():
        shutil.copy2(BASE, BAK)
        print("backup:", BAK, sha256(BAK))
    steps = [[py, str(T / "Patch-GiroTron-MemoryModule.py"), "--extract",
              str(BASE), str(TMP / "i1.mfs")],
             [py, str(T / "Patch-GiroTron-RamRootFile.py"), "--replace",
              str(TMP / "i1.mfs"), "service/e1000", str(E1000),
              str(TMP / "i2.mfs")],
             [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--replace",
              str(BASE), str(TMP / "i2.mfs"), str(NEW)]]
    for s in steps:
        if run(s) != 0:
            return 1
    shutil.copy2(NEW, BASE)
    print("e1000 novo   :", E1000.stat().st_size, "bytes", sha256(E1000))
    print("imagem entregavel actualizada:", BASE, BASE.stat().st_size,
          "bytes", sha256(BASE))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
