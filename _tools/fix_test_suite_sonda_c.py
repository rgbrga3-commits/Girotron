"""Parte C: testes da sonda-binario (2026-12-18) -- errno, desktop e rc."""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools"
            r"\tests\test_girotron_sonda.py")

NEW = {}

NEW["test_errno_is_translated"] = '''    def test_errors_are_reported_with_errno(self):
        """Cada falha leva o errno e o strerror: 'ausente' nao chega."""
        self.assertSourceContains("ausente (errno %d)")
        self.assertSourceContains("strerror(errno")
        self.assertSourceContains("nao e' ficheiro regular")
'''

NEW["test_desktop_repeats_the_input_stall_report"] = '''    def test_desktop_repeats_the_input_stall_report(self):
        """Um ecra parado tem de deixar prova de frames a subir (ou a parar).

        O aviso de 10 s so saia uma vez; se o BIOS remexer as portas USB e a
        emulacao PS/2 parar de entregar eventos, o utilizador ve "interface
        travada". A repeticao de 30 em 30 s com o contador de frames separa os
        dois casos no registo do arranque.
        """
        self.assertDesktopContains("entrada sem eventos ha %ld s; %d ")
        self.assertDesktopContains("keyboard_idle_last_report + 30")
'''

NEW["test_desktop_ready_is_read_by_existence"] = '''    def test_desktop_ready_is_read_by_existence(self):
        """desktop.ready e um marcador de 0 bytes: ler o conteudo engana."""
        self.assertDesktopContains(\'"/var/run/girotron.desktop.ready"\')
        self.assertDesktopContains("publish_desktop_ready")
        self.assertDesktopLacks(
            \'read_status_component("/var/run/girotron.desktop.ready"\')
'''

NEW["test_boot_log_is_dumped"] = '''    def test_boot_log_is_dumped(self):
        """Sem o boot.log (com data e hora) nao ha cronologia para ler."""
        for path in ("/var/run/girotron-boot.log",
                     "/var/run/girotron-pci-init.log",
                     "/var/run/devmand-debug.log",
                     "/var/run/girotron-hdc.log"):
            with self.subTest(path=path):
                self.assertSourceContains(path)
        self.assertSourceContains("start = info.st_size - cap")
'''

NEW["test_rc_does_not_invoke_ps"] = '''    def test_rc_does_not_depend_on_ps(self):
        """A imagem nao instala o ps: cada uso tem de ser tolerado (|| true)."""
        code = [line for line in RC.splitlines()
                if not line.strip().startswith("#")]
        uses = [line for line in code
                if re.search(r"(^|[\\s;])(/usr)?/bin/ps\\b", line) or
                "/usr/bin/ps" in line]
        for line in uses:
            self.assertIn("|| true", line)
        self.assertIn("GiroTron: processos:", RC)
'''

NEW["test_rc_never_writes_the_terminal_without_a_guard"] = '''    def test_rc_never_writes_the_terminal_without_a_guard(self):
        """O registo em ficheiro vem primeiro; o eco nao pode prender o rc."""
        for line in RC.splitlines():
            stripped = line.strip()
            if "/dev/tty00" not in stripped:
                continue
            self.assertTrue(
                stripped.startswith("#") or
                "girotron_terminal_sink=" in stripped or
                "--desktop >/dev/tty00" in stripped or
                "--vga-ui </dev/tty00" in stripped or
                "2>>/var/run/girotron-vga-ui.log" in stripped,
                "escrita directa no tty00 fora do sink: %r" % stripped)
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
print("parte C: %d testes actualizados" % len(NEW))