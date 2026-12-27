from pathlib import Path

PROJECT = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
TEST_PATH = PROJECT / "_tools" / "tests" / "test_girotron_sonda.py"

with open(TEST_PATH, 'r', encoding='utf-8', errors='replace') as f:
    content = f.read()

# Find the end of the class (before if __name__ == "__main__")
main_pos = content.find('if __name__ == "__main__":')
if main_pos == -1:
    main_pos = len(content)

# New test methods to insert before the main block
new_tests = '''
    # --- Sonda standalone (sonda.c) ---

    def test_sonda_standalone_exists(self):
        """O ficheiro sonda.c existe em minix/commands/girotron_sonda/"""
        self.assertTrue(SONDA_PATH.is_file(), f"falta {SONDA_PATH}")

    def test_sonda_has_main(self):
        """sonda.c tem funcao main()"""
        self.assertSourceContains("int main(void)")

    def test_sonda_read_only_var_run(self):
        """sonda so' le /var/run (nao abre /dev)"""
        self.assertSourceLacks("open.*O_RDWR")
        self.assertSourceLacks("/dev/")
        self.assertSourceLacks("DIOCFLUSH")
        self.assertSourceLacks("gntfs_mount")
        self.assertSourceLacks("mount(")

    def test_sonda_no_fork_alarm_sleep(self):
        """sonda nao usa fork, alarm, sleep"""
        self.assertSourceLacks("fork()")
        self.assertSourceLacks("alarm(")
        self.assertSourceLacks("sleep(")

    def test_sonda_stat_then_open_regular(self):
        """sonda faz stat() e so' abre ficheiros regulares (O_RDONLY|O_NONBLOCK)"""
        self.assertSourceContains("stat(path, &info)")
        self.assertSourceContains("S_ISREG(info.st_mode)")
        self.assertSourceContains("O_RDONLY | O_NONBLOCK")

    def test_sonda_fifo_not_opened(self):
        """FIFO /var/run/girotron-usb.request NAO e' aberto (open bloquearia)"""
        self.assertSourceContains("girotron-usb.request")
        self.assertSourceContains("S_ISFIFO")
        self.assertSourceContains("nao e.*aberto")

    def test_sonda_tables_exist(self):
        """Tabelas fixas: sonda_statuses, sonda_markers, sonda_logs"""
        self.assertSourceContains("sonda_statuses")
        self.assertSourceContains("sonda_markers")
        self.assertSourceContains("sonda_logs")

    def test_sonda_clipboard_atomic_write(self):
        """Relatorio escrito via temp file + rename (atomico para F11)"""
        self.assertSourceContains("SONDA_CLIPBOARD_TMP")
        self.assertSourceContains("rename(SONDA_CLIPBOARD_TMP, SONDA_CLIPBOARD_PATH)")

    def test_sonda_publish_prints_excerpt(self):
        """sonda_publish imprime excerpt no stdout"""
        self.assertSourceContains("sonda_publish")
        self.assertSourceContains("printf")
        self.assertSourceContains("SONDA_CONSOLE_EXCERPT")

    def test_sonda_logs_from_end(self):
        """Registos copiados pelo fim (ultimos N bytes)"""
        self.assertSourceContains("start = info.st_size - cap")
        self.assertSourceContains("lseek(fd, start, SEEK_SET)")

    def test_sonda_budget_reserve(self):
        """Tecto global do relatorio (SONDA_BUDGET_RESERVE)"""
        self.assertSourceContains("SONDA_BUDGET_RESERVE")
        self.assertSourceContains("SONDA_REPORT_MAX")

    def test_sonda_compact_service_status(self):
        """Funcao compact_service_status traduz estados"""
        self.assertSourceContains("compact_service_status")
        self.assertSourceContains("ativo")
        self.assertSourceContains("aguardando")
        self.assertSourceContains("timeout")

    # --- Console executa /usr/bin/sonda ---

    def test_console_executes_sonda_binary(self):
        """Console lanca /usr/bin/sonda via fork+execl"""
        self.assertDesktopContains("/usr/bin/sonda")
        self.assertDesktopContains("execl")
        self.assertDesktopContains("fork()")

    def test_console_no_embedded_console_probe_for_sonda(self):
        """Console NAO chama console_probe para o comando sonda"""
        sonda_block = DESKTOP[DESKTOP.find('strcmp(command, "sonda")'):DESKTOP.find('strcmp(command, "sonda")') + 500]
        self.assertNotIn("console_probe", sonda_block)

    def test_console_shows_sonda_output(self):
        """Console mostra a saida da sonda (stdout do filho)"""
        self.assertDesktopContains("binario /usr/bin/sonda")

    # --- Secoes do relatorio ---

    def test_sonda_source_files_listed(self):
        """As fontes de /var/run estao listadas nas tabelas"""
        for src in SONDA_SOURCE_FILES:
            with self.subTest(file=src):
                self.assertIn(src, SONDA)

    # --- Gerenciador de Status log ---

    def test_status_log_written(self):
        """Gerenciador de Status escreve /var/run/girotron-status.log"""
        self.assertDesktopContains("STATUS_LOG_PATH")
        self.assertDesktopContains("/var/run/girotron-status.log")
        self.assertDesktopContains("status_log_write")
'''

# Insert before the main block
content = content[:main_pos] + new_tests + "\n" + content[main_pos:]

with open(TEST_PATH, 'w', encoding='utf-8') as f:
    f.write(content)
print('Part 2 updated')
