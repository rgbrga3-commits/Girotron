#!/usr/bin/env python3
"""Testes do rc.local do GiroTron (minix/releasetools/girotron-15b-rc.local).

S56 (2026-12-25): a sonda do HP (25-12 16:49, imagem S54F) mostrou a lista de
processos SEM `log` nem `syslogd` (e sem `random`/`pty`/`uds`/`ipc`): o
rc.local estava preso no `wait "$usb_startup_pid"` do worker do boot-log USB
(20 min a procurar um pendrive que nao existe) e o /usr/etc/rc -- que sobe
esses servicos DEPOIS do rc.local -- nunca chegava la'.  Sem syslogd nao ha
/var/log/messages e o netinit ficava cego.
"""
import re
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
ROOT = TOOLS.parent
RC_LOCAL = ROOT / "minix/releasetools/girotron-15b-rc.local"


class GiroTronRcLocalTests(unittest.TestCase):
    def test_s56_usb_bootlog_wait_is_bounded(self):
        """O `wait "$usb_startup_pid"` passou a espera limitada (60 s).

        O worker continua em segundo plano; o rc.local segue e o /usr/etc/rc
        sobe `log`/`syslogd`.  Sem isto o HP ficava sem /var/log/messages.
        """
        text = RC_LOCAL.read_text(encoding="utf-8", errors="replace")
        # o comentario da marca e a espera limitada
        self.assertIn("GT-S56", text)
        self.assertIn("usb_wait=0", text)
        self.assertIn('while [ "$usb_wait" -lt 60 ] &&\n'
                      '                    kill -0 "$usb_startup_pid"', text)
        self.assertIn("USB boot-log worker segue em segundo plano", text)
        # o `wait` sem tecto saiu (so' fica o do caminho "ja' morreu")
        self.assertNotIn('        if [ -n "$usb_startup_pid" ]; then\n'
                         '            if wait "$usb_startup_pid"; then',
                         text)
        self.assertIn('elif wait "$usb_startup_pid"; then', text)

    def test_s56_rc_local_keeps_the_bootlog_error_report(self):
        """O resto do ramo do boot-log USB fica igual: o exit do worker
        continua a ser registado quando ele morre dentro dos 60 s."""
        text = RC_LOCAL.read_text(encoding="utf-8", errors="replace")
        self.assertIn('boot_status "GiroTron: USB boot-log worker exited '
                      '($usb_worker_status)"', text)
        # o worker do HDC continua a ser esperado como antes
        self.assertIn('if wait "$hdc_startup_pid"; then', text)

    def test_s56_rc_local_is_still_sh_syntax(self):
        """O rc.local e' lido pelo /bin/sh do MINIX: sem `<<<`, sem `[[`."""
        text = RC_LOCAL.read_text(encoding="utf-8", errors="replace")
        self.assertNotIn("<<<", text)
        self.assertNotIn("[[ ", text)
        # a espera limitada usa apenas `[` e `kill -0` (ash do MINIX)
        match = re.search(r"usb_wait=0.*?done", text, re.S)
        self.assertIsNotNone(match)
        block = match.group(0)
        self.assertIn("sleep 5", block)
        self.assertIn("usb_wait=$((usb_wait + 5))", block)


if __name__ == "__main__":
    unittest.main()
