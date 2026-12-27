#!/usr/bin/env python3
"""Testes do rasto do driver rtl8169 (S56, 2026-12-25).

A sonda do HP (25-12 16:49, imagem S54F) mostrou `rtl8169=nao(dl=0)` sem UMA
linha do driver: no HP nao havia /var/log/messages (o rc.local prendia o
/usr/etc/rc antes do `up log`/`daemonize syslogd`).  O S56 poe o driver a
escrever em /var/run/girotron-rtl8169.log (RAM, visivel na sonda) e da' ao
servico `ipc ... vfs` + `uid 0;` (sem o uid o driver corria com uid 12 e o
open() dava EACCES=13 -- medido no ensaio).
"""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
ROOT = TOOLS.parent
PATCH = TOOLS / "tmp-s56-rtl8169-patch.py"
PRISTINE = TOOLS / "tmp-s56/rtl8169-s48.c"
IMG = TOOLS / "tmp-s56-img.py"


class GiroTronRtl8169TraceTests(unittest.TestCase):
    def test_patch_is_idempotent_and_adds_the_trace(self):
        if not PRISTINE.exists():
            self.skipTest("copia do rtl8169.c (S48) ausente")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "rtl8169.c"
            shutil.copy2(PRISTINE, src)
            first = subprocess.run([sys.executable, str(PATCH), str(src)],
                                   capture_output=True, text=True)
            self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
            text = src.read_text(encoding="utf-8", errors="replace")
            self.assertIn("GT-S56", text)
            self.assertIn('RL_TRACE_PATH "/var/run/girotron-rtl8169.log"', text)
            self.assertIn("static void rl_trace(const char *fmt, ...)", text)
            # os marcos que dizem onde o driver parou
            for marker in ("init: comecei", "init: anunciado",
                           "DL_CONF recebido (first_time=",
                           "DL_CONF -> ENXIO", "DL_CONF -> OK",
                           "probe: devind=", "probe: bar0=",
                           "probe: registos em I/O", "probe: registos em MMIO",
                           "probe: vm_map_phys", "reset: CR=", "reset: TCR=",
                           "init_hw ok: mac="):
                self.assertIn(marker, text)
            # 2.a passagem nao muda nada (idempotente)
            second = subprocess.run([sys.executable, str(PATCH), str(src)],
                                    capture_output=True, text=True)
            self.assertEqual(second.returncode, 0)
            self.assertIn("ja' tem GT-S56", second.stdout)
            self.assertEqual(text, src.read_text(encoding="utf-8",
                                                 errors="replace"))

    def test_trace_open_failure_is_reported_with_errno_and_uid(self):
        """O ensaio mostrou `open ... falhou (errno=13 uid=12)`: sem este
        aviso o rasto falhava em silencio."""
        text = PATCH.read_text(encoding="utf-8", errors="replace")
        self.assertIn("rasto: open %s falhou (errno=%d uid=%d)", text)
        self.assertIn("errno, (int) getuid()", text)
        self.assertIn("#include <errno.h>", text)

    def test_image_gives_the_driver_vfs_and_uid0(self):
        """O driver precisa de `ipc ... vfs` (abrir o ficheiro) e `uid 0;`
        (com uid 12 o open de /var/run da' EACCES)."""
        text = IMG.read_text(encoding="utf-8", errors="replace")
        self.assertIn("SYSTEM pm rs log tty ds vm vfs", text)
        self.assertIn("uid     0;", text)
        self.assertIn("uid 12", text)
        # a imagem leva os quatro ficheiros
        for target in ("etc/system.conf.d/rtl8169", "service/rtl8169",
                       "etc/girotron-netinit", "usr/etc/rc.local"):
            self.assertIn(target, text)


if __name__ == "__main__":
    unittest.main()
