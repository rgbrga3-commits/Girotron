"""Parte B: testes da sonda-binario (2026-12-18) -- leitura, filhos e prazo."""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools"
            r"\tests\test_girotron_sonda.py")

NEW = {}

NEW["test_sonda_no_fork_alarm_sleep"] = '''    def test_sonda_no_fork_alarm_sleep(self):
        """A sonda nao lanca filhos, nao espera e nao cria prazos."""
        self.assertSourceLacks("fork();")
        self.assertSourceLacks("= fork(")
        self.assertSourceLacks("alarm(")
        self.assertSourceLacks("sleep(")
'''

NEW["test_sonda_never_scans_the_whole_bitmap_or_fat"] = '''    def test_sonda_never_mounts_or_scans_a_volume(self):
        """Nem $Bitmap/FAT nem montagens: a leitura e' so' de /var/run."""
        self.assertSourceLacks("gntfs_mount")
        self.assertSourceLacks("gntfs_mount_rw")
        self.assertSourceLacks("mount(")
        self.assertSourceLacks("DIOCFLUSH(")
        self.assertSourceLacks("SONDA_COUNT_LIMIT_CLUSTERS")
'''

NEW["test_sonda_is_read_only_by_default"] = '''    def test_sonda_opens_only_for_reading(self):
        """Todos os open() sao O_RDONLY|O_NONBLOCK (o FIFO nunca bloqueia)."""
        self.assertSourceContains("O_RDONLY | O_NONBLOCK")
        self.assertSourceLacks("O_WRONLY")
        self.assertSourceLacks("O_RDWR")
'''

NEW["test_sonda_does_not_write_the_parent_console_buffer"] = '''    def test_sonda_does_not_write_the_parent_console_buffer(self):
        """O binario nao guarda o espelho em memoria do console (sonda_report)."""
        self.assertSourceLacks("sonda_report_length")
        self.assertSourceLacks("sonda_report[")
        self.assertSourceContains("sonda_publish")
'''

NEW["test_sonda_child_has_a_deadline"] = '''    def test_sonda_has_no_deadline_or_child_mode(self):
        """Sem filho nao ha prazo nem 'modo filho': os simbolos sairam todos."""
        self.assertSourceLacks("SONDA_CHILD_MAX_SECONDS")
        self.assertSourceLacks("sonda_child_mode")
        self.assertSourceLacks("alarm(")
'''

NEW["test_probes_every_present_block_node"] = '''    def test_sonda_does_not_list_block_nodes(self):
        """A lista de nos de bloco saiu do relatorio (era a sonda de /dev)."""
        self.assertSourceLacks("sonda_nodes_add")
        self.assertSourceLacks("SONDA_MOUNT_LIMIT")
        self.assertSourceLacks("SONDA_PROBE_LIMIT")
'''

NEW["test_never_opens_the_usb_request_fifo"] = '''    def test_never_opens_the_usb_request_fifo(self):
        """O FIFO usb.request so pode ser visto com stat(): open() bloqueia."""
        self.assertSourceContains(\'"/var/run/girotron-usb.request"\')
        self.assertSourceContains("S_ISFIFO(info.st_mode)")
        self.assertSourceLacks(\'open("/var/run/girotron-usb.request\')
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
print("parte B: %d testes actualizados" % len(NEW))