"""Contratos da sonda do GiroTron e do relogio da barra de tarefas.

O Eolita so compila com o compilador cruzado do MINIX, por isso o que se pode
fixar aqui e o contrato do *codigo-fonte*: quais as seccoes da sonda, onde ela
le os ficheiros do arranque, e o que ficou proibido depois do primeiro
diagnostico em hardware (2026-11-23), que deu uma leitura errada:

  * a sonda abria /var/run/girotron-usb.request (um FIFO) em O_RDONLY, o que
    bloqueia a interface enquanto ninguem escreve;
  * lia o conteudo de /var/run/girotron.desktop.ready, que e um marcador vazio,
    e escrevia "ausente" com o marcador presente;
  * sondava apenas o PRIMEIRO no de bloco de cada tipo -- e /dev/c0d0p0 existe
    sempre (no do MAKEDEV), mesmo sem driver, o que produziu o falso "o disco
    esta somente leitura para o driver" (errno 6 = ENXIO = sem driver);
  * o relatorio tinha 8 KB, menos do que o registo de arranque do rc;
  * nao havia idades (mtime) nem segunda amostra, e o arranque foi lido a meio.

Cada teste abaixo corresponde a um desses pontos ou ao relogio do topo.
"""

import re
import unittest
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[2]
DESKTOP_PATH = PROJECT / "minix" / "commands" / "girotron" / "girotron_desktop.c"
SONDA_PATH = PROJECT / "minix" / "commands" / "girotron_sonda" / "sonda.c"
RC_PATH = PROJECT / "minix" / "releasetools" / "girotron_x86.rc"
VERIFY_PATH = PROJECT / "_tools" / "Verify-GiroTron-Final-Image.sh"
SERVER_PATH = PROJECT / "minix" / "servers" / "girotron" / "main.c"
BUILD_PATH = PROJECT / "Build-GiroTron-RAMRoot-Image.sh"

DESKTOP = DESKTOP_PATH.read_text(encoding="utf-8", errors="replace")
SONDA = SONDA_PATH.read_text(encoding="utf-8", errors="replace")
RC = RC_PATH.read_text(encoding="utf-8", errors="replace")
VERIFY = VERIFY_PATH.read_text(encoding="utf-8", errors="replace")
BUILD = BUILD_PATH.read_text(encoding="utf-8", errors="replace")

# Seccoes que o ficheiro sonda.txt (F11 do Eolita) tem de trazer, pela ordem em
# que o diagnostico as precisa de ler.
SONDA_SECTIONS = (
    "ESTADOS DOS SERVICOS",
    "MARCADORES E PID DO ARRANQUE",
    "REGISTOS DE /var/run",
    "REGISTO DE ARRANQUE",
    "GERENCIADOR DE STATUS",
    "CONTROLADORES USB",
    "ERROS DO RC",
    "SERVIDOR PCI",
    "DEVMAND",
    "ENTRADA USB HID",
    "REDE",
    "ENTRADA",
    "DESKTOP",
    "ARRANQUE GRAFICO",
    "VERIFICACAO FAT",
    "URB STATS",
    "SONDA DO TERMINAL",
    "ESCRITA NO TERMINAL",
    "IA - ARRANQUE",
    "IA - SERVICO",
    "IA - AUTOTESTE",
    "AVX",
    "ESCRITA USB",
)

# Ficheiros de estado que a sonda le e que nao sao escritos pelo rc: o servidor
# HDC escreve o primeiro, o driver /service/hdaudio o segundo, o desktop o
# terceiro (o clipboard) e o quarto (o veredicto de som sobre /dev/audio).
SONDA_EXTRA_STATE_FILES = (
    "girotron-hdc.status",
    "girotron-hdaudio.status",
    "girotron-clipboard.txt",
    "girotron-som.status",
)

# Ficheiros de /var/run que a sonda le (estado publicado por rc/servicos/desktop)
SONDA_SOURCE_FILES = (
    "girotron-pci.status",
    "girotron-at-wini.status",
    "girotron-hdc-boot.status",
    "girotron-hdc.status",
    "girotron-usb.status",
    "girotron-devmand.status",
    "girotron-input.status",
    "girotron-pckbd.status",
    "girotron-hdaudio.status",
    "girotron-som.status",
    "girotron-net.status",
    "girotron-ai-kernel-test.status",
    "girotron-status.log",
    "girotron-boot.log",
    "girotron-hdc.log",
    "devmand-debug.log",
    "girotron-usb-hid.log",
    "girotron-net.log",
    "girotron-input.log",
    "girotron-desktop.log",
    "girotron-vga-ui.log",
    "girotron-fat-verify.log",
    "girotron-urbstats",
    "girotron-bootlog-probe.log",
    "girotron-bootlog-write.log",
    "girotron-ai-kernel-test.log",
    "girotron-ai-kernel-test-service.log",
    "girotron-ai-selftest.log",
    "girotron-avx-test.log",
    "girotron-usb-write-error.log",
)


def grab_function(text, name):
    """Corpo de uma funcao C (com as chaves), por nome. "" se nao existir."""
    pattern = re.compile(
        r"^[A-Za-z_][\w \t\*]*\b" + re.escape(name) + r"\s*\([^;{]*\)\s*\{", re.M
    )
    match = pattern.search(text)
    if match is None:
        return ""
    start = text.index("{", match.start())
    depth = 0
    for index in range(start, len(text)):
        if text[index] == "{":
            depth += 1
        elif text[index] == "}":
            depth -= 1
            if depth == 0:
                return text[start:index + 1]
    return text[start:]


def grab_shell_function(text, name):
    """Corpo de uma funcao POSIX shell (name() { ... }), por nome."""
    pattern = re.compile(r"^[ \t]*" + re.escape(name) + r"\s*\(\)\s*\{", re.M)
    match = pattern.search(text)
    if match is None:
        return ""
    start = text.index("{", match.start())
    depth = 0
    for index in range(start, len(text)):
        if text[index] == "{":
            depth += 1
        elif text[index] == "}":
            depth -= 1
            if depth == 0:
                return text[start:index + 1]
    return text[start:]


class GiroTronSondaTests(unittest.TestCase):
    # As assercoes sobre o ficheiro inteiro imprimem-no todo quando falham (10
    # mil linhas): estes dois ajudantes mostram so o trecho que interessa.
    def assertSourceContains(self, needle, text=None):
        text = DESKTOP if text is None else text
        if needle not in text:
            self.fail("nao encontrado no codigo: %r" % needle)

    def assertSourceLacks(self, needle, text=None):
        text = DESKTOP if text is None else text
        if needle in text:
            index = text.index(needle)
            start = max(0, index - 70)
            self.fail("nao devia estar no codigo: %r\ncontexto: %r"
                      % (needle, text[start:index + len(needle) + 70]))


    def assertDesktopContains(self, needle, msg=None):
        if needle not in DESKTOP:
            self.fail(msg or f"esperava encontrar '{needle}' em girotron_desktop.c")

    def assertDesktopLacks(self, needle, msg=None):
        if needle in DESKTOP:
            self.fail(msg or f"NAO devia encontrar '{needle}' em girotron_desktop.c")

    def assertSourceContains(self, needle, source=SONDA, msg=None):
        if needle not in source:
            self.fail(msg or f"esperava encontrar '{needle}' em {SONDA_PATH.name}")

    def assertSourceLacks(self, needle, source=SONDA, msg=None):
        if needle in source:
            self.fail(msg or f"NAO devia encontrar '{needle}' em {SONDA_PATH.name}")

    def test_report_holds_the_boot_log(self):
        """8 KB nao davam para o registo de arranque do rc (varios KB)."""
        self.assertSourceContains("#define SONDA_REPORT_MAX 32768")

    def test_sections_present(self):
        for section in SONDA_SECTIONS:
            with self.subTest(section=section):
                self.assertSourceContains(section)

    def test_never_opens_the_usb_request_fifo(self):
        """O FIFO usb.request so pode ser visto com stat(): open() bloqueia."""
        self.assertSourceContains('"/var/run/girotron-usb.request"')
        self.assertSourceContains("S_ISFIFO(info.st_mode)")
        self.assertSourceLacks('open("/var/run/girotron-usb.request')
    def test_desktop_ready_is_read_by_existence(self):
        """desktop.ready e um marcador de 0 bytes: ler o conteudo engana."""
        self.assertDesktopContains('"/var/run/girotron.desktop.ready"')
        self.assertDesktopContains("publish_desktop_ready")
        self.assertDesktopLacks(
            'read_status_component("/var/run/girotron.desktop.ready"')
    def test_sonda_does_not_list_block_nodes(self):
        """A lista de nos de bloco saiu do relatorio (era a sonda de /dev)."""
        self.assertSourceLacks("sonda_nodes_add")
        self.assertSourceLacks("SONDA_MOUNT_LIMIT")
        self.assertSourceLacks("SONDA_PROBE_LIMIT")
    def test_errors_are_reported_with_errno(self):
        """Cada falha leva o errno e o strerror: 'ausente' nao chega."""
        self.assertSourceContains("ausente (errno %d)")
        self.assertSourceContains("strerror(errno")
        self.assertSourceContains("nao e' ficheiro regular")
    def test_state_files_match_the_rc(self):
        """Nenhum registo inventado: todos os caminhos sao escritos por alguem."""
        table = SONDA.split("static const sonda_log_t sonda_logs[] = {")[1]
        table = table.split("};")[0]
        paths = re.findall(r'"(/var/run/[^"]+)"', table)
        self.assertGreaterEqual(len(paths), 20)
        for path in paths:
            with self.subTest(path=path):
                self.assertTrue(path.startswith("/var/run/"))
                self.assertTrue(path in RC or path in DESKTOP,
                                "ninguem escreve %s" % path)
    def test_service_status_paths_match_the_rc(self):
        """Os doze .status lidos sao escritos pelo rc, servicos ou desktop."""
        table = SONDA.split(
            "static const sonda_status_t sonda_statuses[] = {")[1]
        table = table.split("};")[0]
        paths = re.findall(r'"(/var/run/[^"]+)"', table)
        self.assertEqual(len(paths), 12)
        for path in paths:
            with self.subTest(path=path):
                self.assertTrue(path in RC or path in DESKTOP,
                                "ninguem escreve %s" % path)
        self.assertIn("/var/run/girotron-hdc.status", DESKTOP)
    def test_hdc_status_comes_from_the_server(self):
        """girotron-hdc.status e do servidor HDC: confirma-se na origem."""
        server = SERVER_PATH.read_text(encoding="utf-8", errors="replace")
        self.assertIn("/var/run/girotron-hdc.status", server)

    def test_timeout_residues_match_run_with_timeout(self):
        """Os residuos que o rc grava continuam a existir para o relatorio."""
        self.assertIn(
            "/var/run/girotron-timeout-${timeout_command_pid}.cancel", RC)
        self.assertIn(
            "/var/run/girotron-timeout-${timeout_command_pid}.expired", RC)
    def test_timeout_expiration_cannot_be_reported_as_success(self):
        body = grab_shell_function(RC, "run_with_timeout")
        self.assertIn('rm -f "$timeout_expired"', body)
        self.assertIn("printf 'expired\\n' >\"$timeout_expired\"", body)
        self.assertIn('[ -f "$timeout_expired" ]', body)
        self.assertIn("return 124", body)

    def test_keyboard_services_do_not_use_the_timeout_wait_wrapper(self):
        """RS_NOBLOCK already returns on acceptance; shell wait misreports 127."""
        body = grab_shell_function(RC, "run_service_start")
        self.assertIn("input|pckbd)", body)
        self.assertIn('"$@"', body)
        self.assertIn(
            'run_with_timeout "$start_service_timeout" "$@"', body)
        start_service = grab_shell_function(RC, "start_boot_service")
        self.assertIn(
            'run_service_start "$service_component" 20', start_service)
        self.assertNotIn("run_with_timeout 20 /bin/service", start_service)

    def test_minixai_selftest_requires_explicit_opt_in(self):
        body = RC.split("# --- minixai:", 1)[1].split(
            "# ---", 1)[0]
        self.assertIn('if [ -z "$girotron_ai_role" ]; then', body)
        self.assertIn("girotron_ai_role=off", body)
        self.assertIn('if [ "$girotron_ai_role" != off ]', body)

    def test_boot_log_is_dumped(self):
        """Sem o boot.log (com data e hora) nao ha cronologia para ler."""
        for path in ("/var/run/girotron-boot.log",
                     "/var/run/girotron-pci-init.log",
                     "/var/run/devmand-debug.log",
                     "/var/run/girotron-hdc.log"):
            with self.subTest(path=path):
                self.assertSourceContains(path)
        self.assertSourceContains("start = info.st_size - cap")
    def test_sonda_opens_only_for_reading(self):
        """Todos os open() sao O_RDONLY|O_NONBLOCK (o FIFO nunca bloqueia)."""
        self.assertSourceContains("O_RDONLY | O_NONBLOCK")
        self.assertSourceLacks("O_WRONLY |")
        self.assertSourceLacks("O_RDWR |")
    def test_sonda_never_mounts_or_scans_a_volume(self):
        """Nem $Bitmap/FAT nem montagens: a leitura e' so' de /var/run."""
        self.assertSourceLacks("gntfs_mount")
        self.assertSourceLacks("gntfs_mount_rw")
        self.assertSourceLacks("mount(")
        self.assertSourceLacks("DIOCFLUSH(")
        self.assertSourceLacks("SONDA_COUNT_LIMIT_CLUSTERS")
    def test_sonda_has_no_deadline_or_child_mode(self):
        """Sem filho nao ha prazo nem 'modo filho': os simbolos sairam todos."""
        self.assertSourceLacks("SONDA_CHILD_MAX_SECONDS")
        self.assertSourceLacks("sonda_child_mode")
        self.assertSourceLacks("alarm(")
    def test_sonda_does_not_write_the_parent_console_buffer(self):
        """O binario nao guarda o espelho em memoria do console (sonda_report)."""
        self.assertSourceLacks("sonda_report_length")
        self.assertSourceLacks("sonda_report[")
        self.assertSourceContains("sonda_publish")
    def test_console_launches_and_reaps_the_sonda_child(self):
        """O console lanca /usr/bin/sonda e recolhe o filho sem esperar."""
        self.assertDesktopContains('execl("/usr/bin/sonda"')
        self.assertDesktopContains("window->console_pid = child;")
        self.assertDesktopContains("console_reap")
        self.assertDesktopContains("waitpid(windows[slot].console_pid")
    def test_sonda_binary_never_probes_devices(self):
        """A sonda-binario nao sonda nos de bloco: so' le /var/run."""
        self.assertSourceLacks("/dev/usb_disk")
        self.assertSourceLacks("/dev/c0d")
        self.assertSourceLacks("O_RDWR |")
        self.assertSourceLacks("O_WRONLY |")
        self.assertSourceLacks("DIOCFLUSH(")
        self.assertSourceContains("stat(path, &info)")
    def test_report_has_no_verdict_section(self):
        """O veredicto sobre /dev saiu: a sonda so' copia os registos."""
        self.assertSourceLacks("VEREDICTO")
        self.assertSourceLacks("probe->driver_absent")
        self.assertSourceContains("compact_service_status")
    def test_sonda_never_writes_to_a_terminal(self):
        """A escrita no ecra/serie (que prendia o arranque) saiu da sonda."""
        self.assertSourceLacks('"/dev/tty00"')
        self.assertSourceLacks('"/dev/console"')
        self.assertSourceLacks("O_WRONLY")
        self.assertSourceLacks("EAGAIN")
    def test_rc_never_writes_the_terminal_without_a_guard(self):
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
    def test_rc_probes_the_terminal_with_a_deadline(self):
        """probe_terminal tem prazo: terminal cheio nao trava o arranque."""
        body = grab_shell_function(RC, "probe_terminal")
        self.assertIn("run_with_timeout 3", body)
        self.assertIn("girotron_terminal_ok=no", body)
        self.assertIn("\n    probe_terminal\n", RC)

    def test_rc_hdc_worker_does_not_own_pci_status(self):
        """So o worker do PCI escreve em pci.status (P1 da sonda de 24-11)."""
        self.assertNotIn('write_component_status pci "aguardando USB host"', RC)
        self.assertIn("GiroTron: HDC aguardando PCI", RC)

    def test_rc_keeps_internal_storage_when_pci_fails(self):
        """Falhar o PCI nao pode matar o atacamento do disco interno (P4)."""
        self.assertIn("USB sem host", RC)
        self.assertIn("a seguir o armazenamento interno", RC)
        self.assertNotIn(
            'boot_status "GiroTron: PCI indisponivel; HDC nao iniciado"', RC)

    def test_input_devices_are_optional_and_retried(self):
        """A interface abre sem input e tenta reabrir os nos depois."""
        body = grab_function(DESKTOP, "open_input_devices")
        self.assertIn('open("/dev/kbdmux"', body)
        self.assertIn('open("/dev/mousemux"', body)
        self.assertIn("keyboard_fd = -1;", body)
        self.assertIn("mouse_fd = -1;", body)
        self.assertIn("interface abre na mesma", body)
        self.assertNotIn("return -1;", body)
        self.assertIn("try_reopen_input_devices()", DESKTOP)
        self.assertIn("desktop_boot_log(", body)
        log = grab_function(DESKTOP, "desktop_boot_log")
        self.assertIn("/var/run/girotron-boot.log", log)
        self.assertIn("vfprintf", log)
        # O rc registra a entrada e os nos do rato USB (usb_hid emula o PS/2).
        self.assertIn("girotron_input_report", RC)
        self.assertIn("rato USB nos:", RC)

    def test_desktop_input_polling_uses_pipe_without_select(self):
        frame_start = DESKTOP.index("frame_deferred(void)")
        frame_end = DESKTOP.index("static int open_framebuffer", frame_start)
        frame_deferred = DESKTOP[frame_start:frame_end]
        drain = grab_function(DESKTOP, "drain_input_pipe")
        desktop = grab_function(DESKTOP, "girotron_desktop")

        self.assertIn("input_pipe_pending", frame_deferred)
        self.assertNotIn("select(", frame_deferred)
        self.assertIn("frames >= INPUT_BATCH", drain)
        self.assertIn("input_event_read = drain_input_pipe();", desktop)
        self.assertIn("usleep(RESTART_TICK_MS * 1000);", desktop)
        self.assertIn("input_pipe_read_fd >= 0", desktop)
        self.assertNotIn("FD_SET(input_pipe_read_fd", desktop)
        self.assertNotIn("FD_ISSET(input_pipe_read_fd", desktop)

    def test_partial_input_open_keeps_error_and_tries_both_devices(self):
        body = grab_function(DESKTOP, "open_input_devices")
        keyboard_failure = body.split("if (keyboard_fd < 0) {", 1)[1].split(
            "} else {", 1)[0]
        self.assertNotIn("return 0;", keyboard_failure)
        self.assertNotIn("keyboard_open_error = 0;", keyboard_failure)
        self.assertIn("input_failed = 1;", body)
        self.assertIn("mouse_open_error = 0;", body)

    def test_input_eof_and_read_errors_reopen_and_clear_degraded_state(self):
        reopen = grab_function(DESKTOP, "try_reopen_input_devices")
        self.assertIn(
            "if (keyboard_fd >= 0 && mouse_fd >= 0)\n"
            "        input_failed = 0;", reopen)

        mouse_error = DESKTOP.split(
            "GiroTron Desktop: erro lendo mouse", 1)[1].split(
                "} else if (bytes == 0)", 1)[0]
        self.assertIn("input_failed = 1;", mouse_error)
        self.assertIn("input_retry_last = time(NULL);", mouse_error)

        for device in ("kbdmux", "mousemux"):
            eof = DESKTOP.split("EOF em /dev/" + device, 1)[1].split(
                "input_retry_last = time(NULL);", 1)[0]
            self.assertIn("close(", eof)
            self.assertIn("= -1;", eof)
            self.assertIn("input_failed = 1;", eof)
            self.assertIn("errno != EAGAIN && errno != EINTR", DESKTOP)

    def test_usbd_applies_the_xhci_first_usb_policy(self):
        """Auto limita-se a xHCI para nao tomar a emulacao PS/2 do BIOS."""
        usbd = (PROJECT / "minix" / "drivers" / "usb" / "usbd" / "base" /
                "i386" / "usbd_i386.c").read_text(encoding="utf-8",
                                                  errors="replace")
        table = usbd[usbd.index("usbd_controllers[] = {"):]
        self.assertLess(table.index('"xhci"'), table.index('"ehci"'))
        self.assertNotIn("USBD_POLICY_WHEN_XHCI_EMPTY", usbd)
        self.assertIn('"ehci", ehci_pci_init, ehci_pci_deinit, ehci_pci_has_devices,\n'
                      '\t\tUSBD_POLICY_LEGACY_ONLY', table)
        auto = usbd[usbd.index("/* In normal auto mode"):usbd.index(
            "void\nusbd_deinit_hcd")]
        self.assertIn("!usbd_legacy_controllers_allowed()", auto)
        self.assertIn("EHCI/UHCI/OHCI left to the BIOS", auto)
        self.assertIn("USBD: active host controller: %s", usbd)
        xhci = (PROJECT / "minix" / "drivers" / "usb" / "usbd" / "hcd" /
                "xhci" / "xhci.c").read_text(encoding="utf-8",
                                             errors="replace")
        self.assertIn("PORTSC=0x%08x pp=%u ccs=%u ", xhci)

    def test_usbd_falls_back_when_forced_controller_is_unavailable(self):
        """A missing menu-selected HCD must not block an available xHCI."""
        usbd = (PROJECT / "minix" / "drivers" / "usb" / "usbd" / "base" /
                "i386" / "usbd_i386.c").read_text(encoding="utf-8",
                                                  errors="replace")
        init = usbd[usbd.index("usbd_init_hcd(void)"):]
        forced = init[init.index("if (forced >= 0)"):init.index(
            "/* In normal auto mode")]
        self.assertIn("if (started == 0)", forced)
        self.assertIn("falling back to safe auto policy", forced)
        self.assertNotIn("return EXIT_FAILURE;", forced)
        self.assertIn("Initializing PCI %s host controller", init)
        self.assertIn("USBD: forced host controller(s) ready", forced)

    def test_ramroot_stages_rebuilt_keyboard_services(self):
        """The RAM-root must contain rebuilt, runnable input and pckbd servers."""
        start = BUILD.index(
            'echo "Rebuilding the input server against the current PAE headers"')
        end = BUILD.index('if [ "${GIROTRON_PAE:-0}" = "1" ]', start)
        input_build = BUILD[start:end]
        self.assertIn("for input_service in pckbd input; do", input_build)
        self.assertIn('cp -- "$binary" "$STAGE/service/$input_service"',
                      input_build)
        self.assertIn(
            "'./service/pckbd type=file uid=0 gid=0 mode=0555'",
            input_build)
        self.assertIn(
            "'./service/input type=file uid=0 gid=0 mode=0555'",
            input_build)

    def test_pci_init_trace_is_available_in_qemu_debugcon(self):
        """PCI init stages are observable even when the guest terminal blocks."""
        patch = (PROJECT / "minix" / "patches" /
                 "minix-3.3.0-pci-init-debugcon.patch").read_text(
                     encoding="utf-8", errors="replace")
        installer = (PROJECT / "minix" / "patches" /
                     "apply-girotron-minix-patches.sh").read_text(
                         encoding="utf-8", errors="replace")
        self.assertIn("PCI_INIT %s=%d", patch)
        self.assertIn("sys_outb(0xe9", patch)
        self.assertIn("minix-3.3.0-pci-init-debugcon.patch", installer)
        self.assertIn("minix-3.3.0-pae-pci-debugcon-io.patch", BUILD)
        self.assertIn(
            'patch_name" = "minix-3.3.0-pci-init-debugcon.patch',
            installer)
        pci_build = BUILD[BUILD.index(
            'cd "$MINIX_SRC/minix/drivers/bus/pci"'):]
        pci_build = pci_build[:pci_build.index(
            'if [ "${GIROTRON_PAE:-0}" = "1" ]')]
        self.assertIn('cp -- "$PCI_DRIVER" "$STAGE/service/pci"',
                      pci_build)
        self.assertIn(
            "'./service/pci type=file uid=0 gid=0 mode=0555'",
            pci_build)

    def test_eolite_goto_can_reach_sources_after_first_page(self):
        """Discos/particoes alem das primeiras linhas ficam acessiveis no painel.

        As linhas visiveis deixaram de ser um numero fixo (#define
        EOLITE_GOTO_ROWS): sao calculadas da altura da janela
        (eolite_goto_rows/eolite_list_rows), ou seja um painel mais alto mostra
        mais unidades e as que sobrarem ficam acessiveis pelo scroll.
        """
        self.assertIn(
            "static int eolite_goto_rows(const struct app_window *window)",
            DESKTOP)
        self.assertIn(
            "static int eolite_list_rows(const struct app_window *window)",
            DESKTOP)
        self.assertNotIn("#define EOLITE_GOTO_ROWS", DESKTOP)
        draw = grab_function(DESKTOP, "eolite_draw")
        self.assertIn('"UP"', draw)
        self.assertIn('"DN"', draw)
        self.assertIn("window->eolite_source_scroll + row", draw)
        click = grab_function(DESKTOP, "eolite_click")
        self.assertIn("int max_scroll = eolite_source_count - rows;", click)
        self.assertIn("window->eolite_source_scroll + row", click)
        goto = grab_function(DESKTOP, "eolite_goto")
        self.assertIn("window->eolite_source_scroll + eolite_goto_rows(window))",
                      goto)
        self.assertIn("index - eolite_goto_rows(window) + 1;", goto)

    def test_eolite_mount_errors_are_not_replaced_by_directory_listing(self):
        """Sem montar FAT/NTFS, refresh mantem os dois resultados de mount."""
        refresh = grab_function(DESKTOP, "eolite_refresh")
        self.assertIn("eolite_open_source(window, slot) != 0", refresh)
        self.assertIn("goto mount_failed;", refresh)
        self.assertLess(refresh.index("goto mount_failed;"),
                        refresh.index("eolite_list_ntfs"))
        self.assertIn("mount_failed:", refresh)
        self.assertIn("window->eolite_needs_refresh = 0;", refresh)

        open_window = grab_function(DESKTOP, "open_window")
        help_message = open_window.index('"ENTER entrar  F5 atualiza+grava')
        mount_attempt = open_window.index("eolite_open_source(&windows[slot], slot)")
        self.assertLess(help_message, mount_attempt)
        self.assertNotIn('"ENTER entrar  F5 atualiza+grava',
                         open_window[mount_attempt:])

    def test_eolite_lists_every_usb_partition(self):
        """Um volume numa particao USB posterior tambem tem de ser selecionavel.

        A lista nasce no filho da sonda (eolite_scan_block_nodes), com uma unica
        varredura de /dev: os discos vem do driver + tabela de particoes
        (eolite_add_hd_disk) e os pendrives do recenseamento do devmand
        (usb_diskN), com cada particao publicada (usb_diskNpM) como fonte
        propria.
        """
        self.assertIn("#define EOLITE_SOURCES_MAX 64", DESKTOP)
        # Tectos do recenseamento: 8 discos (IDE/AHCI), 4 pendrives do devmand e
        # as 4 particoes do MBR/GPT de cada um.
        self.assertIn("#define EOLITE_HD_DISKS_MAX 8", DESKTOP)
        self.assertIn("#define EOLITE_USB_DISKS_MAX 4", DESKTOP)
        self.assertIn("#define EOLITE_DISK_PARTS 4", DESKTOP)
        scan = grab_function(DESKTOP, "eolite_scan_block_nodes")
        self.assertIn('opendir("/dev")', scan)
        self.assertIn("eolite_disk_node(entry->d_name)", scan)
        self.assertIn("eolite_usb_part_index(entry->d_name, &node, &part)",
                      scan)
        self.assertIn("usb_part[slot][part] = 1;", scan)
        self.assertIn('"/dev/usb_disk%dp%d"', scan)
        self.assertIn('"/dev/usb_disk%d"', scan)

    def test_usbd_lists_every_usb_controller_it_can_see(self):
        """Sem inventario, "no PCI class 0x0c0320" nao distingue ausencia de falha.

        A sonda de 2026-11-24 (maquina AMD, so xHCI) trazia os tres
        "no PCI class ... controller found" e um xHCI com as quatro portas em
        ccs=0: sem a lista de controladores visiveis nao se podia saber se a
        maquina nao tem EHCI/OHCI nenhum ou se eles existiam e ficaram de fora.
        """
        usbd = (PROJECT / "minix" / "drivers" / "usb" / "usbd" / "base" /
                "i386" / "usbd_i386.c").read_text(encoding="utf-8",
                                                  errors="replace")
        self.assertIn("usbd_pci_usb_inventory", usbd)
        self.assertIn("USBD: USB[%d] %s %s class %06x id %04x:%04x", usbd)
        self.assertIn("USBD: %d PCI USB controller(s) visible", usbd)
        self.assertIn("ddekit_pci_get_slot_name", usbd)
        # O inventario tem de correr antes de qualquer HCD ser escolhido.
        init = usbd[usbd.index("usbd_init_hcd(void)"):]
        self.assertLess(init.index("usbd_pci_usb_inventory();"),
                        init.index("if (forced >= 0)"))

    def test_xhci_uses_the_controller_that_has_a_device(self):
        """Ficar sempre com o primeiro xHCI deixava o teclado invisivel.

        Na maquina AMD de 2026-11-24 o primeiro xHCI tinha 4 portas em RxDetect
        (ccs=0) e o input so existia pela emulacao PS/2 do BIOS. As portas
        tambem passaram a ser relidas depois de alimentadas: ler PORTSC no
        instante seguinte ao reset dava ccs=0 mesmo com dispositivo ligado.
        """
        xhci = (PROJECT / "minix" / "drivers" / "usb" / "usbd" / "hcd" /
                "xhci" / "xhci.c").read_text(encoding="utf-8",
                                             errors="replace")
        self.assertIn("xhci_pci_init_candidate", xhci)
        self.assertIn("XHCI_MAX_CANDIDATES", xhci)
        self.assertIn("xhci_pci_port_survey", xhci)
        self.assertIn("XHCI_PORT_SURVEY_WAIT_MS", xhci)
        self.assertIn("xHCI: using controller %u (%u port(s) with a ", xhci)
        self.assertIn("no xHCI controller reports a device", xhci)
        self.assertIn("ped=%u pls=%u speed=%u", xhci)
        # A sondagem espera entre leituras (o power-up das portas nao e
        # instantaneo) e o candidato entra no scan PCI pelo indice.
        self.assertIn("ddekit_thread_msleep(XHCI_PORT_SURVEY_STEP_MS);", xhci)
        self.assertIn("xhci_find_pci_device(&bus, &device, &function, index)",
                      xhci)

    def test_desktop_repeats_the_input_stall_report(self):
        """Um ecra parado tem de deixar prova de frames a subir (ou a parar).

        O aviso de 10 s so saia uma vez; se o BIOS remexer as portas USB e a
        emulacao PS/2 parar de entregar eventos, o utilizador ve "interface
        travada". A repeticao de 30 em 30 s com o contador de frames separa os
        dois casos no registo do arranque.
        """
        self.assertDesktopContains("entrada sem eventos ha %ld s; %d ")
        self.assertDesktopContains("keyboard_idle_last_report + 30")
    def test_usb2_hcd_diagnostics_reach_the_panel_log(self):
        """printf() nao entra em girotron-hdc.log: so o USB_MSG chega la.

        Sem isto, um relatorio com "xHCI sem portas" nao dizia porque razao o
        EHCI/OHCI/UHCI nao arrancaram no PC real (24-11-2026): as mensagens dos
        tres HCDs USB 2.0 iam para o stdout do servico e perdiam-se.
        """
        hcd_dir = PROJECT / "minix" / "drivers" / "usb" / "usbd" / "hcd"
        standalone_printf = re.compile(r"(?<![A-Za-z_])printf\(")
        controllers = {
            "ehci/ehci.c": "0x0c0320",
            "ohci/ohci.c": "0x0c0310",
            "uhci/uhci.c": "0x0c0300",
        }
        for name, class_code in controllers.items():
            source = (hcd_dir / name).read_text(encoding="utf-8",
                                               errors="replace")
            with self.subTest(hcd=name):
                self.assertIsNone(standalone_printf.search(source))
                self.assertIn("no PCI class " + class_code +
                              " controller found", source)
                self.assertIn("found PCI %s class %06x id %04x:%04x", source)
        usbd = (PROJECT / "minix" / "drivers" / "usb" / "usbd" / "base" /
                "usbd.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("USBD_DIAG_PATH", usbd)
        self.assertIn('"/var/run/girotron-hdc.log"', usbd)

    def test_rc_does_not_depend_on_ps(self):
        """A imagem nao instala o ps: cada uso tem de ser tolerado (|| true)."""
        code = [line for line in RC.splitlines()
                if not line.strip().startswith("#")]
        uses = [line for line in code
                if re.search(r"(^|[\s;])(/usr)?/bin/ps\b", line) or
                "/usr/bin/ps" in line]
        for line in uses:
            self.assertIn("|| true", line)
        self.assertIn("GiroTron: processos:", RC)
    def test_desktop_records_framebuffer_and_frames(self):
        """O ecra preto nao pode ser confundido com um desktop parado."""
        desktop = (PROJECT / "minix" / "commands" / "girotron" /
                   "girotron_desktop.c").read_text(encoding="utf-8",
                                                   errors="replace")
        self.assertIn("framebuffer %ux%u bpp=%u linha=%u bytes=%lu", desktop)
        self.assertIn("primeiro frame escrito no framebuffer", desktop)
        self.assertIn("nenhum evento de teclado em 10 s; %d ", desktop)

    def test_desktop_throttles_readiness_without_input_data(self):
        idle_tick = grab_function(DESKTOP, "desktop_idle_tick")
        main_loop = DESKTOP[DESKTOP.index("int girotron_desktop(void)"):]

        self.assertIn("desktop_idle_ticks++;", idle_tick)
        self.assertIn("if (!input_event_read)", main_loop)
        self.assertIn("desktop_empty_readiness_count++;", main_loop)
        # 2026-12-18: a leitura vazia e a espera sem entrada passaram a usar a
        # cadencia do ciclo (usleep de 50 ms), nao o pause() de 1 s a espera do
        # alarm(1) -- era isso que punha o ciclo a 1 Hz e a interface instavel.
        self.assertIn("usleep(RESTART_TICK_MS * 1000);", main_loop)
        self.assertNotIn("desktop_tick_wait();", main_loop)
        self.assertIn("if (ready == 0)", main_loop)
        self.assertIn("desktop_idle_tick();", main_loop)

    def test_desktop_alarm_interrupts_blocking_input_select(self):
        desktop = (PROJECT / "minix" / "commands" / "girotron" /
                   "girotron_desktop.c").read_text(encoding="utf-8",
                                                   errors="replace")
        main_loop = desktop[desktop.index("int girotron_desktop(void)"):]
        select_start = main_loop.index("desktop_alarm_fired = 0;",
                                       main_loop.index("if (max_fd < 0)"))
        select_end = main_loop.index("loop_trace(\"select returned\")",
                                     select_start)
        select_wait = main_loop[select_start:select_end]

        self.assertIn("alarm_action.sa_flags = 0;", main_loop)
        self.assertIn("sigaction(SIGALRM, &alarm_action, NULL)", main_loop)
        self.assertLess(select_wait.index("alarm(1);"),
                        select_wait.index("ready = select("))
        self.assertLess(select_wait.index("ready = select("),
                        select_wait.index("alarm(0);"))
        self.assertIn("errno == EINTR && desktop_alarm_fired", main_loop)
        self.assertIn("desktop_idle_second();", main_loop)

    def test_usbd_restart_retries_controller_initialization(self):
        usbd = (PROJECT / "minix" / "drivers" / "usb" / "usbd" / "base" /
                "usbd.c").read_text(encoding="utf-8", errors="replace")
        restart = usbd[usbd.index("case SEF_INIT_RESTART:"):]
        restart = restart[:restart.index("default:")]

        self.assertIn("Restarting; reinitializing HCD and devman", restart)
        self.assertIn("return EXIT_SUCCESS;", restart)
        self.assertNotIn("Restarting, not implemented", restart)

    def test_sonda_copies_the_driver_logs(self):
        """Os registos dos controladores entram no relatorio (pelo fim)."""
        for path in ("/var/run/girotron-hdc.log",
                     "/var/run/devmand-debug.log",
                     "/var/run/girotron-usb-hid.log",
                     "/var/run/girotron-input.log"):
            with self.subTest(path=path):
                self.assertSourceContains(path)
        self.assertSourceContains("copiados pelo fim")
    def test_rc_reads_pci_trace_with_minix_ok_semantics(self):
        """init_complete=0 e sucesso: procurar '=1' era um falso alarme."""
        self.assertNotIn("init_complete=1", RC)
        self.assertIn("convencao da MINIX OK=0", RC)
        pci_ready = grab_shell_function(RC, "pci_init_ready")
        self.assertIn("grep -q '^init_complete=0$'", pci_ready)
        start_pci = grab_shell_function(RC, "start_pci_service")
        self.assertIn("if pci_init_ready; then", start_pci)
        self.assertIn("aguardando init_complete", start_pci)
        self.assertIn("PCI nao inicializou; init_complete=0 ausente", start_pci)
        start_service = grab_shell_function(RC, "start_boot_service")
        self.assertIn('if [ "$service_component" = "pci" ]; then',
                      start_service)
        self.assertIn('"iniciando (aguardando init_complete)"',
                      start_service)

    def test_pci_acl_services_wait_for_initialized_pci(self):
        """RS panics if at_wini/AHCI register before the PCI endpoint exists."""
        self.assertIn('if [ "$pci_current_status" = "ativo" ]; then', RC)
        self.assertIn('if [ "$pci_ready" = "yes" ]; then', RC)
        self.assertIn('"desativado (PCI nao inicializado)"', RC)

    def test_rc_dumps_desktop_logs_after_graphical_start_failure(self):
        failure = RC.index(
            'GiroTron: desktop grafico terminou com erro $desktop_status'
        )
        fallback = RC.index("launch_vga_ui_fallback", failure)
        failure_path = RC[failure:fallback]
        self.assertIn(
            "terminal_dump /var/run/girotron-desktop.log 60", failure_path
        )
        self.assertIn(
            "terminal_dump /var/run/girotron-boot.log 60", failure_path
        )

    def test_taskbar_clock_replaces_the_title(self):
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
    def test_verify_script_checks_the_new_sections(self):
        """O verificador da imagem tem de exigir a sonda nova."""
        self.assertTrue(VERIFY_PATH.is_file())
        for section in SONDA_SECTIONS:
            with self.subTest(section=section):
                self.assertIn(section.split(" (")[0], VERIFY)
        self.assertIn("FALHOU", VERIFY)



    # --- Sonda standalone (sonda.c) ---

    def test_sonda_standalone_exists(self):
        """O ficheiro sonda.c existe em minix/commands/girotron_sonda/"""
        self.assertTrue(SONDA_PATH.is_file(), f"falta {SONDA_PATH}")

    def test_sonda_has_main(self):
        """sonda.c tem funcao main()"""
        self.assertSourceContains("int main(void)")

    def test_sonda_read_only_var_run(self):
        """sonda so' le /var/run (nao abre /dev para I/O)"""
        self.assertSourceLacks("open.*O_RDWR")
        self.assertSourceLacks('open.*"/dev/')
        # DIOCFLUSH so' aparece em comentarios, nao em codigo
        self.assertSourceLacks("DIOCFLUSH(")
        self.assertSourceLacks("gntfs_mount")
        self.assertSourceLacks("mount(")

    def test_sonda_no_fork_alarm_sleep(self):
        """A sonda nao lanca filhos, nao espera e nao cria prazos."""
        self.assertSourceLacks("fork();")
        self.assertSourceLacks("= fork(")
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
        self.assertSourceContains("nao e")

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

    # --- Correcoes de 2026-12-18 (sonda-1.md: teclado/rato instaveis) ---

    def test_sonda_lists_the_cycle_watchdog(self):
        """A sonda copia o estado do vigia (girotron-cpu.status)."""
        self.assertIn("/var/run/girotron-cpu.status", SONDA)
        self.assertIn("VIGIA DO CICLO", SONDA)
        self.assertDesktopContains("/var/run/girotron-cpu.status")

    def test_netinit_does_not_refresh_pci(self):
        """A rede NAO faz service refresh pci: derrubava o devmand e o USB."""
        netinit = (PROJECT / "minix" / "releasetools" /
                   "girotron-netinit.sh").read_text(encoding="utf-8",
                                                    errors="replace")
        code = "\n".join(line for line in netinit.splitlines()
                         if not line.strip().startswith("#"))
        self.assertNotIn("service refresh pci", code)
        self.assertIn("pci NAO e' refrescado", netinit)
        self.assertIn("if [ -r /proc/pci ]; then", code)

    def test_netinit_som_loop_is_short(self):
        """O laco do audio no desktop (som_activate) tem 3 voltas, nao 20."""
        self.assertIn("-lt 3 ]; do", DESKTOP)
        self.assertNotIn("-lt 20 ]; do", DESKTOP)

    def test_desktop_late_input_starts_the_pipe_reader(self):
        """Entrada que abre mais tarde volta a ser lida pelo filho (pipe)."""
        main_loop = DESKTOP[DESKTOP.index("int girotron_desktop(void)"):]
        self.assertIn("start_input_reader() == 0", main_loop)
        self.assertIn("leitor em pipe (filho) arrancado", DESKTOP)

    def test_desktop_caps_the_draw_rate(self):
        """Um frame completo custa ~28 ms: o desenho tem teto de taxa."""
        self.assertIn("DESKTOP_DRAW_MIN_MS", DESKTOP)
        self.assertIn("desktop_draw_due()", DESKTOP)
        self.assertIn("if (dirty && !frame_deferred() && desktop_draw_due())",
                      DESKTOP)

    def test_devmand_run_publishes_status_atomically(self):
        """O superviso do devmand publica o estado por tmp+rename."""
        script = (PROJECT / "minix" / "releasetools" /
                  "girotron-devmand-run.sh").read_text(encoding="utf-8",
                                                       errors="replace")
        self.assertIn("write_status()", script)
        self.assertIn('mv -f "$s_tmp" "$status"', script)
        self.assertIn('-d "$status"', script)
        self.assertIn('write_status "TERMINOU', script)

if __name__ == "__main__":
    unittest.main()
