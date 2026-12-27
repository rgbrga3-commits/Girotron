"""Parte A: testes antigos alinhados com a sonda-binario (2026-12-18).

Os testes falhados verificavam funcoes do desktop que deixaram de existir
(sonda_devices, sonda_verdict, sonda_timeline, sonda_errno_meaning,
sonda_terminal, sonda_timeout_residues...). Passam a testar a arquitectura
nova: /usr/bin/sonda so' le /var/run e o console lanca-o com fork+execl.
"""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools"
            r"\tests\test_girotron_sonda.py")

NEW = {}

NEW["test_failed_probe_of_a_node_still_prints_all_nodes"] = '''    def test_sonda_binary_never_probes_devices(self):
        """A sonda-binario nao sonda nos de bloco: so' le /var/run."""
        self.assertSourceLacks("/dev/usb_disk")
        self.assertSourceLacks("/dev/c0d")
        self.assertSourceLacks("O_RDWR")
        self.assertSourceLacks("DIOCFLUSH(")
        self.assertSourceContains("stat(path, &info)")
'''

NEW["test_verdict_uses_physical_evidence"] = '''    def test_report_has_no_verdict_section(self):
        """O veredicto sobre /dev saiu: a sonda so' copia os registos."""
        self.assertSourceLacks("VEREDICTO")
        self.assertSourceLacks("probe->driver_absent")
        self.assertSourceContains("compact_service_status")
'''

NEW["test_timeout_residues_match_run_with_timeout"] = '''    def test_timeout_residues_match_run_with_timeout(self):
        """Os residuos que o rc grava continuam a existir para o relatorio."""
        self.assertIn(
            "/var/run/girotron-timeout-${timeout_command_pid}.cancel", RC)
        self.assertIn(
            "/var/run/girotron-timeout-${timeout_command_pid}.expired", RC)
'''

NEW["test_terminal_probe_never_blocks_the_desktop"] = '''    def test_sonda_never_writes_to_a_terminal(self):
        """A escrita no ecra/serie (que prendia o arranque) saiu da sonda."""
        self.assertSourceLacks('"/dev/tty00"')
        self.assertSourceLacks('"/dev/console"')
        self.assertSourceLacks("O_WRONLY")
        self.assertSourceLacks("EAGAIN")
'''

NEW["test_taskbar_clock_replaces_the_title"] = '''    def test_taskbar_clock_replaces_the_title(self):
        """A barra do topo mostra data e hora em vez do titulo fixo."""
        self.assertDesktopContains(
            '#define TASKBAR_CLOCK_FORMAT "%d-%m-%Y %H:%M:%S"')
        self.assertDesktopContains("taskbar_clock_tick();")
        self.assertDesktopContains("if (taskbar_clock_tick())")
        self.assertDesktopLacks("GIROTRON  |  VBE")
        tick = grab_function(DESKTOP, "taskbar_clock_tick")
        self.assertIn("localtime(&now)", tick)
        self.assertIn("strftime(text, sizeof(text), TASKBAR_CLOCK_FORMAT", tick)
        self.assertIn("now == taskbar_clock_second", tick)
'''

NEW["test_state_files_match_the_rc"] = '''    def test_state_files_match_the_rc(self):
        """Nenhum registo inventado: todos os caminhos sao escritos por alguem."""
        table = SONDA.split("static const sonda_log_t sonda_logs[] = {")[1]
        table = table.split("};")[0]
        paths = re.findall(r\'"(/var/run/[^"]+)"\', table)
        self.assertGreaterEqual(len(paths), 20)
        for path in paths:
            with self.subTest(path=path):
                self.assertTrue(path.startswith("/var/run/"))
                self.assertTrue(path in RC or path in DESKTOP,
                                "ninguem escreve %s" % path)
'''

NEW["test_service_status_paths_match_the_rc"] = '''    def test_service_status_paths_match_the_rc(self):
        """Os doze .status lidos sao escritos pelo rc, servicos ou desktop."""
        table = SONDA.split(
            "static const sonda_status_t sonda_statuses[] = {")[1]
        table = table.split("};")[0]
        paths = re.findall(r\'"(/var/run/[^"]+)"\', table)
        self.assertEqual(len(paths), 12)
        for path in paths:
            with self.subTest(path=path):
                self.assertTrue(path in RC or path in DESKTOP,
                                "ninguem escreve %s" % path)
        self.assertIn("/var/run/girotron-hdc.status", DESKTOP)
'''

NEW["test_sonda_second_sample_includes_driver_logs"] = '''    def test_sonda_copies_the_driver_logs(self):
        """Os registos dos controladores entram no relatorio (pelo fim)."""
        for path in ("/var/run/girotron-hdc.log",
                     "/var/run/devmand-debug.log",
                     "/var/run/girotron-usb-hid.log",
                     "/var/run/girotron-input.log"):
            with self.subTest(path=path):
                self.assertSourceContains(path)
        self.assertSourceContains("copiados pelo fim")
'''

NEW["test_sonda_runs_in_a_child_process"] = '''    def test_console_launches_and_reaps_the_sonda_child(self):
        """O console lanca /usr/bin/sonda e recolhe o filho sem esperar."""
        self.assertDesktopContains(\'execl("/usr/bin/sonda"\')
        self.assertDesktopContains("window->console_pid = child;")
        self.assertDesktopContains("console_reap")
        self.assertDesktopContains("waitpid(windows[slot].console_pid")
'''


def replace_test(text, name, body):
    start = text.find("    def %s(self):" % name)
    assert start != -1, "teste nao encontrado: %s" % name
    end = text.find("\n    def ", start + 5)
    end_alt = text.find("\nif __name__", start + 5)
    if end == -1 or (end_alt != -1 and end_alt < end):
        end = end_alt
    assert end != -1, "fim do teste nao encontrado: %s" % name
    return text[:start] + body + text[end + 1:]


text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")
for name, body in NEW.items():
    text = replace_test(text, name, body)
if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("parte A: %d testes actualizados" % len(NEW))