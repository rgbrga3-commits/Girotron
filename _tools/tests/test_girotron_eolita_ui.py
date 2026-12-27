"""Contratos do Eolita: rotulo "Buscar", borda do campo de pesquisa, altura do
contentor de unidades e estados iniciais publicados em /var/run (sonda)."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
DESKTOP = ROOT / "minix/commands/girotron/girotron_desktop.c"


def desktop_source():
    return DESKTOP.read_text(encoding="utf-8", errors="replace")


def function_body(source, signature):
    search = 0
    while True:
        start = source.index(signature, search)
        brace = source.index("{", start)
        # Salta os prototipos ("...);") e fica com a definicao.
        if ";" not in source[start:brace]:
            break
        search = start + len(signature)
    depth = 0
    for index in range(brace, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[brace:index + 1]
    raise AssertionError("funcao sem fim: " + signature)


class EolitaLabelAndSearch(unittest.TestCase):
    def test_label_above_units_reads_buscar(self):
        source = desktop_source()
        self.assertIn('toolbar_y + 26, "Buscar"', source)
        # O rotulo antigo era o nome da aplicacao; o dock continua a chama-la
        # "Eolita (Ficheiros)", mas o campo acima das unidades passa a "Buscar".
        self.assertNotIn('toolbar_y + 26, "Eolita"', source)

    def test_search_field_has_focus_border(self):
        source = desktop_source()
        body = function_body(source, "static void eolite_draw(")
        self.assertIn("int field_x = list_x - 5;", body)
        self.assertIn("int field_y = toolbar_y + 22;", body)
        # Foco = modo NAME (a tecla 'g' chama eolite_begin_name(window, 4, "")).
        self.assertIn("window->eolite_mode == EOLITE_MODE_NAME ?", body)
        self.assertIn("rgb(37, 99, 235) : rgb(203, 213, 225)", body)
        # O texto do caminho/pesquisa fica DENTRO da caixa.
        self.assertLess(body.index("int field_x"), body.index(
            "draw_text_raw(list_x, toolbar_y + 26, line"))

    def test_g_key_puts_the_search_field_in_focus(self):
        source = desktop_source()
        self.assertIn("ch == 'g' || ch == 'o'", source)
        self.assertIn("eolite_begin_name(window, 4, \"\");", source)


class EolitaVerticalLayout(unittest.TestCase):
    def test_hints_gap_is_defined_and_used(self):
        source = desktop_source()
        self.assertIn("#define EOLITE_HINTS_GAP 40", source)
        body = function_body(source, "static int eolite_goto_rows(")
        self.assertIn("EOLITE_LEFT_FOOT - EOLITE_HINTS_GAP", body)

    def test_containers_drop_five_percent_below_the_search_field(self):
        source = desktop_source()
        self.assertIn("#define EOLITE_TOP_DROP_PCT 5", source)
        body = function_body(source, "static int eolite_goto_top(")
        self.assertIn("EOLITE_GOTO_Y + window->height * EOLITE_TOP_DROP_PCT",
            body)
        draw = function_body(source, "static void eolite_draw(")
        self.assertIn("int goto_y = window->y + TITLE_HEIGHT + "
            "eolite_goto_top(window);", draw)
        self.assertIn("int list_y = goto_y;", draw)
        click = function_body(source, "static void eolite_click(")
        self.assertIn("int goto_top = eolite_goto_top(window);", click)
        self.assertIn("local_y >= goto_top - 3 &&", click)
        self.assertIn("local_y >= goto_top + 14 &&", click)
        self.assertIn("local_x >= EOLITE_LIST_X && local_y >= goto_top + 14)",
            click)
        # O campo de pesquisa continua a acabar em toolbar_y + 36; o topo novo
        # (44 + 30 = 74 em 614 px de janela) deixa-o bem acima dos titulos.
        self.assertLess(8 + 22 + 14, 44 + 30)

    def test_file_container_has_the_same_vertical_length(self):
        source = desktop_source()
        bottom = function_body(source, "static int eolite_sources_bottom(")
        self.assertIn("eolite_goto_top(window) - 5 + eolite_goto_rows(window) "
            "* 13 + 16", bottom)
        rows = function_body(source, "static int eolite_list_rows(")
        self.assertIn("eolite_sources_bottom(window)", rows)
        self.assertIn("(eolite_goto_top(window) + 14)) / 15", rows)
        draw = function_body(source, "static void eolite_draw(")
        # A moldura do contentor de ficheiros usa a MESMA linha de fim.
        self.assertIn("draw_focus_outline(list_x - 4, goto_y - 5,", draw)
        self.assertIn("eolite_sources_bottom(window) - "
            "(eolite_goto_top(window) - 5)", draw)

    def test_containers_end_above_the_key_hints_and_match(self):
        source = desktop_source()
        title = int(re.search(r"#define TITLE_HEIGHT (\d+)", source).group(1))
        goto_y = int(re.search(r"#define EOLITE_GOTO_Y (\d+)", source).group(1))
        left_foot = int(re.search(r"#define EOLITE_LEFT_FOOT (\d+)",
            source).group(1))
        gap = int(re.search(r"#define EOLITE_HINTS_GAP (\d+)",
            source).group(1))
        drop = int(re.search(r"#define EOLITE_TOP_DROP_PCT (\d+)",
            source).group(1))
        # Eolita abre com 4/5 do ecra (1024x768 no QEMU do HP).
        for screen_height in (768, 600, 480):
            height = min(screen_height * 4 // 5, screen_height - 120)
            top = goto_y + height * drop // 100
            rows = (height - title - top - left_foot - gap) // 13
            self.assertGreaterEqual(rows, 1)
            frame_bottom = top - 5 + rows * 13 + 16
            hint_top = height - left_foot - 22
            self.assertLess(frame_bottom, hint_top,
                "contentor invade as teclas em %d px" % screen_height)
            # As quatro linhas de teclas e a linha de estado continuam dentro
            # da janela.
            self.assertLessEqual(hint_top + 36 + 8, height - 22)
            # O contentor de ficheiros termina na MESMA linha do de unidades.
            list_rows = (frame_bottom - (top + 14)) // 15
            self.assertGreaterEqual(list_rows, 1)
            list_bottom = top + 14 + list_rows * 15
            self.assertLessEqual(list_bottom, frame_bottom)
            self.assertGreater(list_bottom, frame_bottom - 15)
            # O campo de pesquisa (toolbar_y+22..+36) nao toca no topo novo.
            self.assertLess(8 + 36, top)


class IdleStatusPublication(unittest.TestCase):
    def test_states_are_published_only_when_missing(self):
        source = desktop_source()
        body = function_body(source, "static void status_publish_once(")
        self.assertIn("access(path, F_OK) == 0", body)
        self.assertIn("O_WRONLY | O_CREAT | O_EXCL", body)

    def test_som_net_and_ai_are_covered(self):
        source = desktop_source()
        body = function_body(source, "static void idle_status_publish(")
        self.assertIn('"/var/run/girotron-net.status"', body)
        self.assertIn("SOM_STATUS_PATH", body)
        self.assertIn('"/var/run/girotron-ai-kernel-test.status"', body)
        # A IA so' e' declarada desativada quando as flags do arranque nao
        # existem: nunca se escreve por cima de um teste em curso.
        self.assertIn('access("/etc/girotron-ai-kernel-test", F_OK) != 0',
            body)
        self.assertIn('access("/etc/girotron-ai-kernel-test.conf", F_OK) != 0',
            body)
        # O som espera pelo censo de /dev (nao inventa "ativo" cedo demais).
        self.assertIn("eolite_audio_census_ready", body)
        self.assertIn("eolite_audio_present_cached() ?", body)

    def test_hook_runs_at_startup_and_on_the_ten_second_poll(self):
        source = desktop_source()
        self.assertEqual(source.count("idle_status_publish();"), 2)
        self.assertIn("som_status_load();\n    idle_status_publish();", source)
        self.assertIn("som_status_load();\n            idle_status_publish();",
            source)

    def test_does_not_start_services(self):
        source = desktop_source()
        for signature in ("static void idle_status_publish(",
                          "static void status_publish_once("):
            body = function_body(source, signature)
            for forbidden in ("fork", "execl", "service", "system(", "sleep"):
                self.assertNotIn(forbidden, body,
                    "%s nao pode usar %s" % (signature, forbidden))


class DifferentialFramebufferFlush(unittest.TestCase):
    """O flush deixou de escrever os 3 MiB do ecra inteiro a cada frame."""

    def test_only_changed_rows_are_written(self):
        source = desktop_source()
        body = function_body(source, "static int flush_framebuffer(")
        self.assertIn("memcmp(destination, source, bytes) != 0", body)
        self.assertIn("write_framebuffer_rows(block_first, row - block_first)",
            body)
        self.assertIn("write_framebuffer_rows(block_first, "
            "screen_height - block_first)", body)
        # O write unico de framebuffer_bytes (o ecra inteiro) ja' nao existe.
        self.assertNotIn("framebuffer_bytes - written", body)
        helper = function_body(source, "static int write_framebuffer_rows(")
        self.assertIn("lseek(framebuffer_fd, (off_t)offset, SEEK_SET)", helper)
        self.assertIn("framebuffer_output + offset + written", helper)
        self.assertIn("total - written", helper)

    def test_screen_is_still_repainted_fully_in_ram(self):
        source = desktop_source()
        body = function_body(source, "static void draw_desktop(void)")
        self.assertIn("fill_rect(0, 0, (int)screen_width, (int)screen_height,",
            body)


class CycleWatchdog(unittest.TestCase):
    """Vigia do ciclo: mede, publica em /var/run e nao lanca processos."""

    def test_publishes_cpu_status(self):
        source = desktop_source()
        self.assertIn('#define WATCHDOG_PATH "/var/run/girotron-cpu.status"',
            source)
        self.assertIn('#define WATCHDOG_TMP_PATH '
            '"/var/run/girotron-cpu.tmp"', source)
        body = function_body(source, "static void watchdog_publish(")
        self.assertIn("rename(WATCHDOG_TMP_PATH, WATCHDOG_PATH)", body)
        self.assertIn("iteracoes/s=", body)
        self.assertIn("loop_max_ms=", body)
        self.assertIn("draw_max_ms=", body)
        self.assertIn("cpu_self=", body)
        self.assertIn("secoes(ms/s):", body)
        self.assertIn("procs: ", body)

    def test_reads_the_pm_table_without_procfs(self):
        source = desktop_source()
        body = function_body(source, "static void watchdog_sample(")
        self.assertIn("getsysinfo(PM_PROC_NR, SI_PROC_TAB, mtab, sizeof(mtab))",
            body)
        self.assertIn("watchdog_note_process(", body)
        self.assertIn("times(&cpu)", body)
        self.assertNotIn("opendir(", body)
        self.assertNotIn("fopen(", body)

    def test_does_not_start_services(self):
        source = desktop_source()
        for signature in ("static void watchdog_sample(",
                          "static void watchdog_publish(",
                          "static void watchdog_second("):
            body = function_body(source, signature)
            for forbidden in ("fork", "execl", "system(", "sleep"):
                self.assertNotIn(forbidden, body,
                    "%s nao pode usar %s" % (signature, forbidden))

    def test_hooks_are_in_the_main_loop(self):
        source = desktop_source()
        self.assertIn("watchdog_note_iteration();", source)
        self.assertIn("watchdog_second();", source)
        self.assertIn("watchdog_note_section(WATCHDOG_SEC_INPUT,", source)
        self.assertIn("watchdog_note_section(WATCHDOG_SEC_PRODUTO,", source)
        self.assertIn("watchdog_note_section(WATCHDOG_SEC_RELOGIO,", source)
        self.assertIn("watchdog_note_section(WATCHDOG_SEC_USB,", source)
        self.assertIn("watchdog_note_section(WATCHDOG_SEC_CONSOLE,", source)
        self.assertIn("watchdog_note_section(WATCHDOG_SEC_JOBS,", source)
        self.assertIn("watchdog_note_section(WATCHDOG_SEC_DRAW,", source)
        # O vigia escreve no registo de arranque a cada 10 s.
        self.assertIn('desktop_boot_log("vigia: iter/s=', source)

    def test_second_sample_is_time_driven(self):
        # A amostra por segundo nao pode depender do temporizador do ciclo:
        # se o ciclo ficar preso, o vigia tem de continuar a publicar.
        source = desktop_source()
        body = function_body(source, "static void watchdog_note_iteration(")
        self.assertIn("watchdog_ms_since(&watchdog_second_last, &now) >= 1000",
            body)
        self.assertIn("watchdog_second();", body)
        idle = function_body(source, "static void desktop_idle_tick(void)")
        self.assertNotIn("watchdog_second();", idle)

    def test_iteration_hook_runs_before_the_sections(self):
        # watchdog_note_iteration tem de ser chamado no topo do ciclo, antes
        # das seccoes medidas, para o periodo nao incluir o proprio trabalho.
        source = desktop_source()
        note = source.find("watchdog_note_iteration();")
        first_section = source.find("watchdog_note_section(WATCHDOG_SEC_INPUT,")
        self.assertNotEqual(note, -1)
        self.assertNotEqual(first_section, -1)
        self.assertLess(note, first_section)


class EolitaRefreshAndDrawCost(unittest.TestCase):
    """2026-12-18: a lentidao do Eolita (sonda repetida e IPC dentro do desenho).

    Medido no QEMU perfil HP com o rasto `diag:`/`draw lento:`:
      - a sonda de volumes levava 551 `stat()` por sonda (censo de /dev);
      - cada `eolite_refresh()` voltava a lancar o filho da sonda;
      - o `draw_desktop()` fazia `stat()`/`access()` ao /var/run (IPC ao VFS):
        com o VFS ocupado um frame chegou a 31,7 s (desenho=31,6 s, flush=0,1 s).
    """

    def test_refresh_does_not_relaunch_the_volume_scan(self):
        source = desktop_source()
        self.assertIn("static void eolite_scan_sources_list(void)", source)
        body = function_body(source, "static void eolite_refresh(")
        self.assertIn("eolite_scan_sources_list();", body)
        self.assertNotIn("eolite_scan_sources();", body)
        self.assertNotIn("eolite_diag_start();", body)
        # A lista MINIX nao pode chamar a sonda (o pedido e' do scan_sources).
        only_list = function_body(source, "static void eolite_scan_sources_list(")
        self.assertNotIn("eolite_diag_start", only_list)
        self.assertIn("eolite_diag_start();",
            function_body(source, "static void eolite_scan_sources(void)"))

    def test_dev_census_has_no_stat_per_entry(self):
        source = desktop_source()
        self.assertIn("static int eolite_diag_dev_is_block(", source)
        census = function_body(source, "static int eolite_diag_dev_is_block(")
        self.assertIn("usb_disk", census)
        self.assertIn("name[0] == 'c'", census)
        child = function_body(source, "static void eolite_diag_child(void)")
        self.assertNotIn("stat(path, &info)", child)
        self.assertIn("eolite_diag_dev_is_block(entry->d_name)", child)

    def test_draw_desktop_does_not_do_ipc(self):
        source = desktop_source()
        draw = function_body(source, "static void draw_desktop(void)")
        for forbidden in ("refresh_usb_hid_status()", "access(",
                          "stat(", "fopen(", "opendir("):
            self.assertNotIn(forbidden, draw,
                "draw_desktop nao pode pedir IPC (%s)" % forbidden)
        # O ciclo faz as duas leituras antes de desenhar (seccao "usb").
        self.assertIn("refresh_usb_hid_status();\n            "
            "refresh_started_indicators();", source)

    def test_slow_frame_is_logged_with_draw_and_flush_split(self):
        source = desktop_source()
        self.assertIn('desktop_boot_log("draw lento: total=%d ms desenho=%d ms "',
            source)
        self.assertIn("flush_last_blocks", source)


class EolitaBatch20261219(unittest.TestCase):
    """Pedidos de 2026-12-19: sem som de arranque, previa de texto recortada e
    rolavel, visor de imagem (PNG/GIF/BMP) e shell estilo cmd (texto de cima
    para baixo, prompt a seguir a ultima linha)."""

    def test_startup_sound_is_gone(self):
        source = desktop_source()
        self.assertNotIn("player_startup_sound", source,
            "o som de abertura saiu do arranque")
        self.assertNotIn("startup_sound_done", source)

    def test_text_preview_is_clipped_to_the_file_container(self):
        source = desktop_source()
        draw = function_body(source, "static void eolite_draw(")
        self.assertNotIn("eolite_list_rows(window) + 6", source,
            "o texto nao pode ser desenhado para la' da moldura")
        self.assertIn("eolite_sources_bottom(window) - 6", draw)
        self.assertIn("rows_visible", draw)
        self.assertIn("int text_bottom", draw)

    def test_text_preview_scrolls_one_line_and_one_page(self):
        source = desktop_source()
        key = function_body(source, "static void eolite_key(")
        self.assertIn("eolite_text_scroll(window, 1)", key)
        self.assertIn("eolite_text_scroll(window, -1)", key)
        self.assertIn("eolite_text_scroll(window, eolite_preview_rows(window))",
            key)
        self.assertIn("eolite_text_scroll(window, -eolite_preview_rows(window))",
            key)
        # A linha visivel e' estado da janela e o desenho le-a.
        self.assertIn("int eolite_text_row;", source)
        self.assertIn("int first = window->eolite_text_row;", source)

    def test_image_viewer_has_png_gif_and_bmp_decoders(self):
        source = desktop_source()
        for signature in ("static int eolite_image_decode_png(",
                          "static int eolite_image_decode_gif(",
                          "static int eolite_image_decode_bmp(",
                          "static int eolite_image_load("):
            self.assertIn(signature, source)
        # O PNG usa o inflate que ja' descomprime os .tgz do pkgin.
        png = function_body(source, "static int eolite_image_decode_png(")
        self.assertIn("ginflate_raw(idat.data + 2", png)
        self.assertIn('#include "girotron_inflate.h"', source)

    def test_eolita_enter_opens_images_instead_of_dumping_binary(self):
        source = desktop_source()
        enter = function_body(source, "static void eolite_enter(")
        self.assertIn("eolite_image_is_name(item->name)", enter)
        self.assertIn("eolite_image_load(window, slot, item, &note)", enter)
        self.assertIn("window->eolite_image_view = 1;", enter)
        # O JPEG baseline ja' tem descodificador proprio (2026-12-19, S21);
        # o aviso ficou so' para o progressivo/corrompido.
        self.assertNotIn("JPEG ainda sem descodificador", source)
        self.assertIn("imagem invalida (ou JPEG progressivo, ainda sem suporte)",
            source)
        # A previa sabe que esta' a mostrar imagem e desenha-a ajustada.
        draw = function_body(source, "static void eolite_draw(")
        self.assertIn("if (window->eolite_image_view)", draw)
        self.assertIn("eolite_draw_image(", draw)

    def test_jpeg_decoder_is_baseline_and_integer_only(self):
        """JPEG baseline (SOF0/SOF1) descodificado pelo Eolita, sem double e
        pela assinatura FFD8 (nao pela extensao)."""
        source = desktop_source()
        for signature in ("static int eolite_image_decode_jpeg(",
                          "static int eolite_jpeg_decode_scan(",
                          "static void eolite_jpeg_idct(",
                          "static int eolite_jpeg_huff(",
                          "static void eolite_jpeg_build_huff("):
            self.assertIn(signature, source)
        decode = function_body(source, "static int eolite_image_decode_jpeg(")
        self.assertIn("marker == 0xc0 || marker == 0xc1", decode)
        self.assertIn("marker == 0xc4", decode)
        # Regressao: o teste dos SOF nao suportados (0xc2..0xcf) nao pode
        # apanhar o 0xc4 (DHT) nem o 0xcc (DAC).
        self.assertIn("marker >= 0xc2 && marker <= 0xcf && marker != 0xc4 &&",
            decode)
        self.assertIn("marker == 0xda", decode)
        # A carga do visor despacha o JPEG pela assinatura (FF D8 FF).
        load = function_body(source, "static int eolite_image_load(")
        self.assertIn("bytes[0] == 0xff && bytes[1] == 0xd8", load)
        self.assertIn("eolite_image_decode_jpeg(bytes, total", load)
        # IDCT inteira: nada de virgula flutuante no bloco JPEG.
        jpeg_start = source.index("JPEG baseline (2026-12-19, S21)")
        jpeg_end = source.index("static int eolite_image_load(", jpeg_start)
        jpeg_block = source[jpeg_start:jpeg_end]
        for forbidden in ("double ", "float ", "sin(", "cos("):
            self.assertNotIn(forbidden, jpeg_block)
        # Regressao: o atalho "linha so' DC" da 2.a passagem le ws[0] tal
        # como vem da 1.a passagem (ja' escalado por PASS1_BITS) -- voltar a
        # multiplicar por (1 << PASS1_BITS) punha o DC 4x maior (blocos de
        # croma chapados com cor errada).
        idct = function_body(source, "static void eolite_jpeg_idct(")
        self.assertNotIn("* (1L << EOLITE_JPEG_PASS1_BITS),\n"
            "                EOLITE_JPEG_PASS1_BITS + 3) + 128", idct)
        self.assertIn("EOLITE_JPEG_DESCALE((long)in[0],", idct)

    def test_shell_draws_top_down_and_prompt_follows_the_text(self):
        source = desktop_source()
        draw = function_body(source, "static void draw_shell(")
        self.assertIn("first = total > prows ? total - prows : 0;", draw)
        self.assertIn("prompt_row = drawn", draw)
        self.assertIn("int py = y + 4 + prompt_row * 12;", draw)
        self.assertNotIn("int py = y + 4 + prows * 12;", draw,
            "o prompt nao fica preso a ultima linha do painel")
        # A linha viva (o que o PTY/console escreveu sem '\n') e' desenhada
        # entre o historico e o prompt.
        self.assertIn("live_len", draw)
        self.assertIn("draw_text_raw(x, y + 4 + drawn * 12, live,",
            draw)

    def test_shell_line_model_and_pty_screen_starts_at_top(self):
        """O '\n' fecha a linha viva no scrollback (modo CMD); no modo PTY o
        ecra (grid) comeca limpo e na linha 0; ao desligar o PTY o ecra passa
        para o scrollback."""
        source = desktop_source()
        feed = function_body(source, "static void shell_feed(")
        self.assertIn("if (window->shell_pty_active) {", feed)
        self.assertIn("shell_commit_line(window);", feed)
        self.assertIn("shell_line_grid_clear(window);", feed)
        self.assertIn("shell_scroll_up(window);", feed)
        start = function_body(source, "static int shell_pty_start(")
        self.assertIn("shell_clear(window);", start)
        self.assertNotIn("shell_feed(window, '\\n');", start,
            "o PTY nao pode arrancar com um '\n' antes da mensagem")
        stop = function_body(source, "static void shell_pty_stop(")
        self.assertIn("shell_commit_row(window, row);", stop)
        self.assertIn("shell_line_grid_clear(window);", stop)

    def test_shell_builtins_clear_ls_and_dir(self):
        """Comandos embutidos: clear/cls, ls e dir (com paginas)."""
        source = desktop_source()
        self.assertIn("static int shell_builtin_run(", source)
        self.assertIn("static int shell_builtin_list(", source)
        run = function_body(source, "static int shell_builtin_run(")
        self.assertIn('strcmp(cmd, "clear")', run)
        self.assertIn('strcmp(cmd, "cls")', run)
        self.assertIn('strcmp(cmd, "ls")', run)
        self.assertIn('strcmp(cmd, "dir")', run)
        listing = function_body(source, "static int shell_builtin_list(")
        self.assertIn("opendir(path)", listing)
        self.assertIn("readdir(directory)", listing)
        self.assertIn("rewinddir(directory)", listing)
        self.assertIn("closedir(directory)", listing)
        self.assertIn("--- pagina %d de %d", listing)
        self.assertIn("<DIR>", listing)
        # Chamado nos dois caminhos da Shell (CMD e PTY) antes do /bin/sh.
        shell_run = function_body(source, "static void shell_run(")
        self.assertIn("shell_builtin_run(window, line)", shell_run)
        key = function_body(source, "static void shell_key(")
        self.assertIn("shell_builtin_run(window, line)", key)
        launch = function_body(source, "static int shell_launch_line(")
        self.assertIn("shell_builtin_run(window, line)", launch)

    def test_eolita_file_list_click_is_not_swallowed_by_units_panel(self):
        """O ramo de clique das Unidades tem de se limitar ao painel
        esquerdo; sem a guarda de local_x qualquer clique na lista de
        ficheiros trocava de unidade (o JPEG nunca abria pelo rato)."""
        source = desktop_source()
        click = function_body(source, "static void eolite_click(")
        self.assertIn("local_x >= 0 && local_x < EOLITE_LIST_X &&", click)
        unit_at = click.index("local_x >= 0 && local_x < EOLITE_LIST_X &&")
        file_at = click.index("if (local_x >= EOLITE_LIST_X &&", unit_at)
        self.assertLess(unit_at, file_at)


class MonitorConfig20261220(unittest.TestCase):
    """Pedido do operador (2026-12-20): janela de configuracao do monitor ao
    clicar na resolucao (VBE WxH) da barra de topo -- seletor de resolucoes
    (maiores acima de 1024x768, menores abaixo), seletor de cores 16/32 e
    botao IMPLANTAR; a escolha grava a linha vesa do BOOT.CFG e abre o modal
    de reinicio com temporizador; cancelar o reinicio repoe o BOOT.CFG."""

    def test_resolution_list_has_modes_above_and_below_1024x768(self):
        source = desktop_source()
        for token in ("{ 1600, 1200 }", "{ 1280, 1024 }", "{ 1024, 768 }",
                      "{ 800, 600 }", "{ 640, 480 }"):
            self.assertIn(token, source)
        self.assertIn("#define VIDEO_MODE_ROWS", source)

    def test_video_modal_has_two_selectors_and_implantar(self):
        source = desktop_source()
        draw = function_body(source, "static void draw_video_modal(void)")
        self.assertIn("CONFIGURAR MONITOR (VBE)", draw)
        self.assertIn("16 BITS", draw)
        self.assertIn("32 BITS", draw)
        self.assertIn("IMPLANTAR", draw)
        self.assertIn("maiores acima de 1024x768, menores abaixo", draw)
        click = function_body(source, "static void video_modal_click(void)")
        self.assertIn("video_apply_pending_mode();", click)
        key = function_body(source, "static int video_modal_key(")
        self.assertIn("video_apply_pending_mode();", key)
        self.assertIn("INPUT_KEY_ESCAPE", key)

    def test_click_on_top_bar_mode_opens_monitor_window(self):
        source = desktop_source()
        click = function_body(source, "static void handle_click(void)")
        self.assertIn("video_mode_box(&vx, &vy, &vw, &vh);", click)
        self.assertIn("video_modal_open();", click)
        self.assertIn("if (video_modal_active) {", click)
        self.assertIn("video_modal_click();", click)

    def test_bootcfg_iso_writer_and_restore(self):
        source = desktop_source()
        self.assertIn('#define VIDEO_BOOTCFG_DEVICE "/dev/c0d0p0"', source)
        loc = function_body(source, "static int video_bootcfg_locate(")
        self.assertIn("BOOT.CFG;1", loc)
        self.assertIn("pvd + 156 + 2", loc)
        apply_mode = function_body(source,
            "static int video_bootcfg_apply_mode(")
        self.assertIn('"vesa %dx%dx%d"', apply_mode)
        self.assertIn('memcmp(original + line_start, "menu=", 5)',
            apply_mode)
        self.assertIn("record_offset + 10", source)
        restore = function_body(source, "static int video_bootcfg_restore(")
        self.assertIn("video_bootcfg_write(fd, video_bootcfg_backup,",
            restore)

    def test_framebuffer_reads_real_mode_from_kernel_info(self):
        """O /service/fb nao tem FBIOGET_VSCREENINFO e o PUT so aceita o modo
        do arranque: o desktop tem de ler o modo real (VBE) por
        sys_getinfo(GET_KINFO_FRAMEBUFFER), senao um arranque em 800x600x16
        (escolhido na janela do monitor) falhava no open_framebuffer()."""
        source = desktop_source()
        self.assertIn("#include <minix/syslib.h>", source)
        self.assertIn("#include <machine/framebuffer.h>", source)
        open_fb = function_body(source, "static int open_framebuffer(void)")
        self.assertIn("sys_getinfo(GET_KINFO_FRAMEBUFFER, &info,", open_fb)
        self.assertIn("pedido.bits_per_pixel = info.mfi_depth;", open_fb)
        self.assertIn("fixed.line_length = info.mfi_stride;", open_fb)

    def test_implantar_opens_restart_modal_and_cancel_reverts(self):
        source = desktop_source()
        apply_mode = function_body(source,
            "static void video_apply_pending_mode(")
        self.assertIn("video_bootcfg_apply_mode(width, height, bpp)",
            apply_mode)
        self.assertIn('restart_open_modal("configuracao do monitor");',
            apply_mode)
        self.assertIn("video_bootcfg_pending = 1;", apply_mode)
        cancel = function_body(source, "static void restart_modal_cancel(")
        self.assertIn("video_cancel_pending_adjustments();", cancel)
        revert = function_body(source,
            "static void video_cancel_pending_adjustments(")
        self.assertIn("video_bootcfg_restore()", revert)
        self.assertIn("video_bootcfg_pending = 0;", revert)
        # ESC no modal de reinicio e clique fora da caixa cancelam (revertem).
        keys = function_body(source, "static void handle_key(")
        self.assertIn("restart_modal_cancel();", keys)
        click = function_body(source, "static void handle_click(void)")
        self.assertIn("restart_modal_cancel();", click)
        self.assertIn("restart_modal_confirm();", click)


class RelatorioReal20261220(unittest.TestCase):
    """Relatorio do operador no PC real (2026-12-20): (1) falta 1366x768 no
    seletor; (2) "ERRO 2 no ISO/BOOT.CFG" ao gravar -- o BOOT.CFG tem de ser
    procurado em todos os candidatos (no HP o /dev/c0d0p0 e' outra particao);
    (3) botao no topo do Eolita para fixar a imagem como fundo (full stretch);
    (4) Associacoes com foco por TAB/clique (borda muda de cor), "X" a direita
    para apagar a linha e setas na lista; (5) o icone de som sobrepunha-se ao
    "֍" (reiniciar/desligar) e comia-lhe o clique."""

    def test_resolution_1366x768_above_1024x768(self):
        source = desktop_source()
        self.assertIn("{ 1366, 768 }", source)
        table = function_body(source, "static const struct video_mode_row")
        self.assertIn("{ 1366, 768 }", table)
        self.assertLess(table.index("{ 1280, 1024 }"),
            table.index("{ 1366, 768 }"))
        self.assertLess(table.index("{ 1366, 768 }"),
            table.index("{ 1024, 768 }"))

    def test_modal_layout_follows_the_six_rows(self):
        source = desktop_source()
        draw = function_body(source, "static void draw_video_modal(void)")
        click = function_body(source, "static void video_modal_click(void)")
        for macro in ("VIDEO_ROWS_Y", "VIDEO_CORES_Y", "VIDEO_BPP_Y",
                      "VIDEO_IMPLANT_Y", "VIDEO_MESSAGE_Y"):
            self.assertIn("#define " + macro, source)
        self.assertIn("VIDEO_BPP_Y", draw)
        self.assertIn("VIDEO_IMPLANT_Y", draw)
        self.assertIn("VIDEO_MESSAGE_Y", draw)
        self.assertIn("VIDEO_BPP_Y", click)
        self.assertIn("VIDEO_IMPLANT_Y", click)
        self.assertNotIn("y + 194", draw)
        self.assertNotIn("y + 228", draw)

    def test_bootcfg_searches_every_candidate_device(self):
        source = desktop_source()
        self.assertIn("video_bootcfg_devices[]", source)
        self.assertIn('"/dev/usb_disk0"', source)
        self.assertIn('"/dev/usb_disk2"', source)
        self.assertIn('"/dev/c0d1p0"', source)
        opener = function_body(source,
            "static int video_bootcfg_open(")
        self.assertIn("video_bootcfg_locate(fd, 0, extent, size, record_offset)",
            opener)
        self.assertIn("video_bootcfg_scan_iso(fd, &base)", opener)
        self.assertIn("video_bootcfg_base = base;", opener)
        self.assertIn("video_bootcfg_device_index = index;", opener)
        apply_mode = function_body(source,
            "static int video_bootcfg_apply_mode(")
        self.assertIn("video_bootcfg_open(&extent, &size, &record, &device)",
            apply_mode)
        restore = function_body(source, "static int video_bootcfg_restore(")
        self.assertIn("video_bootcfg_open(&extent, &size, &record, NULL)",
            restore)
        pending = function_body(source, "static void video_apply_pending_mode(")
        self.assertIn("result == -12", pending)
        self.assertIn("sem ISO/BOOT.CFG", pending)

    def test_eolita_fundo_button_fixes_the_image_as_wallpaper(self):
        source = desktop_source()
        self.assertIn("EOLITE_TBTN_WALLPAPER", source)
        label = function_body(source, "static const char *eolite_tbtn_label(")
        self.assertIn('EOLITE_TBTN_WALLPAPER: return "FUNDO"', label)
        table = function_body(source, "static int eolite_toolbar_buttons(")
        self.assertIn("window->eolite_image_view", table)
        self.assertIn("EOLITE_TBTN_WALLPAPER", table)
        click = function_body(source, "static void eolite_click(")
        self.assertIn("wallpaper_set_from_eolite() == 0", click)
        setter = function_body(source, "static int wallpaper_set_from_eolite(")
        self.assertIn("eolite_image_pixels", setter)
        self.assertIn("screen_w", setter)
        draw_desktop = function_body(source, "static void draw_desktop(void)")
        self.assertIn("wallpaper_draw();", draw_desktop)
        blit = function_body(source, "static void wallpaper_draw(void)")
        self.assertIn("screen_width", blit)
        self.assertIn("screen_height", blit)

    def test_assoc_focus_borders_x_and_mouse(self):
        source = desktop_source()
        draw = function_body(source, "static void draw_assoc(")
        self.assertIn("window->util_focus == 0 ?", draw)
        self.assertIn("window->util_focus == 1 ?", draw)
        self.assertIn("window->util_focus == 2 ?", draw)
        self.assertIn("draw_focus_outline(", draw)
        self.assertIn('"X"', draw)
        click = function_body(source, "static void assoc_click(")
        self.assertIn("assoc_delete_row(window, i);", click)
        self.assertIn("assoc_apply(window);", click)
        self.assertIn("assoc_save_all(window);", click)
        delete_row = function_body(source, "static void assoc_delete_row(")
        self.assertIn("assoc_count--;", delete_row)
        keys = function_body(source, "static void assoc_key(")
        self.assertIn("assoc_delete_row(window, window->util_selected);", keys)
        self.assertIn("INPUT_KEY_TAB", keys)
        click_window = function_body(source, "static void click_window(")
        self.assertIn("assoc_click(window, local_x, y, content_y);",
            click_window)

    def test_sound_icon_no_longer_covers_the_restart_icon(self):
        source = desktop_source()
        box = function_body(source, "static void som_icon_box(")
        self.assertIn("eternity_button_box(&icon_x, &icon_y, &icon_size)",
            box)
        self.assertIn("*x = icon_x - *width - 8;", box)
        click = function_body(source, "static void handle_click(void)")
        eternity_at = click.index('restart_open_modal("icone da barra");')
        som_at = click.index("som_activate();")
        self.assertLess(eternity_at, som_at)
        self.assertLess(som_at, click.index("som_report();"))


class RedeSoAPedido20261220(unittest.TestCase):
    """2026-12-20: a rede nao pode arrancar na inicializacao -- so' a pedido
    (comando `inet`/`rede` no console, botao INET do modal de drivers ou o
    APLICAR do modal de internet), e o log do devmand deixa de escrever
    dezenas de MB por arranque (lentidao na montagem das particoes)."""

    def test_desktop_marks_the_explicit_network_request(self):
        source = desktop_source()
        self.assertIn("#include <stdlib.h>", source)
        body = function_body(source, "static void net_activate(void)")
        marker = body.index('setenv("GIROTRON_NET_REQUEST", "1", 1)')
        execl = body.index('execl("/bin/sh", "sh", "/etc/girotron-netinit"')
        self.assertLess(marker, execl)

    def test_startup_publishes_network_as_disabled(self):
        source = desktop_source()
        body = function_body(source, "static void idle_status_publish(void)")
        self.assertIn("status_publish_once(\"/var/run/girotron-net.status\"",
            body)
        self.assertIn("desativado (a pedido: icone de rede / netinit)", body)


class Lentidao20261220(unittest.TestCase):
    """Relato 2026-12-20 (segundo): a montagem das particoes do HD esta' lenta,
    adicionar atalhos no ambiente de trabalho trava o teclado/rato (e os
    atalhos aparecem e desaparecem) e o painel do monitor nao consegue gravar a
    resolucao/cor num registo persistente."""

    def test_desktop_icons_are_not_rescanned_every_two_seconds(self):
        source = desktop_source()
        loop = source
        # So' de 30 em 30 s (por diferenca de ticks, nao por modulo: o ciclo
        # pode saltar valores e os icones nunca eram atualizados).
        self.assertIn("desktop_idle_ticks - desktop_icons_stamp >=", loop)
        self.assertIn("(unsigned long)(10 * DESKTOP_HEARTBEAT_TICKS)", loop)
        self.assertNotIn("desktop_idle_ticks % (2 * DESKTOP_HEARTBEAT_TICKS)",
            loop)
        self.assertNotIn("desktop_idle_ticks % (30 * DESKTOP_HEARTBEAT_TICKS)",
            loop)
        # A lista e' refeita quando a sonda de volumes termina (o rc.local cria
        # /desktop/sons depois da interface aparecer).
        poll = function_body(source, "static void eolite_diag_poll(void)")
        self.assertIn("desktop_icons_rescan();", poll)
        rescan = function_body(source, "static void desktop_icons_rescan(void)")
        floor = rescan.index("directory = opendir(DESKTOP_ICON_DIR);")
        self.assertNotIn("desktop_icon_count = 0;", rescan[:floor])

    def test_volume_probe_has_a_single_automatic_round(self):
        source = desktop_source()
        self.assertIn("#define EOLITE_DIAG_RETRIES 1", source)


class SondaAPedidoERegistoVesa20261220(unittest.TestCase):
    """Relato 2026-12-20 (terceiro): a lentidao do HD, a sonda a pedido no
    clique, o registo persistente do modo de video (LBA 1 do disco fixo, lido
    pelo monitor) e a correcao do auto (opcao 1) do boot."""

    def test_volume_probe_runs_only_on_click_or_f5(self):
        source = desktop_source()
        child = function_body(source, "static void eolite_diag_child(void)")
        self.assertIn("if (!eolite_diag_full &&", child)
        self.assertIn("strcmp(source->device, eolite_diag_target) != 0", child)
        self.assertIn("probes[index].open_error = EOLITE_PROBE_ON_DEMAND;",
            child)
        self.assertIn('fprintf(file, "src|%s|%s%c"', child)
        request = function_body(source, "static void eolite_diag_request(")
        self.assertIn("eolite_diag_target", request)
        self.assertIn("eolite_diag_pending = 1;", request)
        click = function_body(source, "static void eolite_click(")
        self.assertIn("eolite_diag_request(eolite_sources[index].device);",
            click)
        f5 = function_body(source, "static void eolite_list_key(")
        self.assertIn("eolite_diag_full = 1;", f5)
        boot = function_body(source, "static void eolite_boot_scan_poll(void)")
        self.assertIn("eolite_diag_full = 0;", boot)

    def test_video_record_lives_on_the_fixed_disk_lba1(self):
        source = desktop_source()
        record = function_body(source, "static int video_record_write(")
        self.assertIn('memcpy(sector, VIDEO_RECORD_MAGIC, 8);', record)
        self.assertIn("video_put_le32(sector + 8, (unsigned int)width);",
            record)
        self.assertIn("video_put_le32(sector + 12, (unsigned int)height);",
            record)
        self.assertIn("video_put_le32(sector + 16, (unsigned int)bpp);",
            record)
        self.assertIn("sum += sector[i];", record)
        self.assertIn("video_put_le32(sector + 20, sum);", record)
        self.assertIn("VIDEO_RECORD_LBA * VIDEO_RECORD_SECTOR", record)
        self.assertIn('"GTVESA01"', source)
        opener = function_body(source, "static int video_record_open(")
        self.assertIn("start_lba < 2", opener)
        apply_mode = function_body(source,
            "static int video_bootcfg_apply_mode(")
        self.assertIn("if (video_record_write(width, height, bpp) == 0)",
            apply_mode)
        restore = function_body(source, "static int video_bootcfg_restore(")
        self.assertIn("video_record_restore()", restore)
        # O painel aceita qualquer resolucao da lista (o fb le o modo real).
        apply_pending = function_body(source,
            "static void video_apply_pending_mode(void)")
        self.assertNotIn("so' 1024x768", apply_pending)

    def test_fb_query_uses_the_get_direction(self):
        """2026-12-20: o bug que impedia 800x600/1366x768.

        Em MINIX `_IOR` (GET) e' IOC_OUT = 0x40000000 e `_IOW` (PUT) e'
        IOC_IN = 0x80000000. O `fb_query` usava 0x80000000 nos GET e o servico
        fb respondia ENOTTY (errno 25); o desktop so' funcionava a 1024x768
        porque caia no FBIOPUT do mesmo modo. O modo real passa a ser lido.
        """
        source = desktop_source()
        query = function_body(source, "static int fb_query(int fd,")
        self.assertIn("request = 0x40000000UL | (0x56UL << 8) | number;",
            query)
        self.assertIn("request = 0x40000000UL | (size << 16) | (0x56UL << 8) | "
            "number;", query)
        # O primeiro pedido de leitura tem de ser IOC_OUT (nao IOC_IN).
        first_in = query.index("0x80000000UL")
        first_out = query.index("0x40000000UL")
        self.assertLess(first_out, first_in)
        # O diagnostico guarda a etapa e os valores que recusaram o modo.
        opener = function_body(source, "static int open_framebuffer(void)")
        self.assertIn("framebuffer recusado (%s)", opener)
        self.assertIn('stage = "bitfields RGB 8-8-8";', opener)
        self.assertIn('stage = "line_length";', opener)

class SenhaNoSegundoLBARegistoEBloco20261220(unittest.TestCase):
    """Relato 2026-12-20 (quarto): senha num segundo LBA (comando `senha` no
    shell e no console, fallback USB), confirmacao no arranque antes de
    liberar a interface, e a trava de transferencias do OHCI (kbd + rato)."""

    def test_password_record_lives_on_lba2_with_usb_fallback(self):
        source = desktop_source()
        self.assertIn('#define PASS_RECORD_MAGIC "GTPASS01"', source)
        self.assertIn("#define PASS_RECORD_FIRST_LBA 2U", source)
        self.assertIn("#define PASS_RECORD_LAST_LBA 8U", source)
        self.assertIn('"/dev/c0d0"', source)
        self.assertIn('"/dev/usb_disk0"', source)
        finder = function_body(source, "static int pass_record_find(")
        self.assertIn("mbr[510] != 0x55", finder)
        self.assertIn("lba < start", finder)
        record = function_body(source, "static int pass_record_write(")
        self.assertIn("memcpy(sector, PASS_RECORD_MAGIC, 8);", record)
        self.assertIn("memcpy(sector + 12, salt, PASS_SALT_LEN);", record)
        self.assertIn("memcpy(sector + 28, hash, PASS_HASH_LEN);", record)
        self.assertIn("video_put_le32(sector + 60, pass_crc32(sector, 60));",
            record)
        self.assertIn("pass_kdf(password, salt, PASS_ITERATIONS, hash);",
            record)
        self.assertIn("lba * PASS_RECORD_SECTOR", record)

    def test_password_is_hashed_not_stored_in_clear(self):
        source = desktop_source()
        kdf = function_body(source, "static void pass_kdf(")
        self.assertIn("pass_sha256_update(&ctx, salt, PASS_SALT_LEN);", kdf)
        self.assertIn("pass_sha256_update(&ctx, password, strlen(password));",
            kdf)
        self.assertIn("for (i = 1; i < iterations; i++) {", kdf)
        command = function_body(source, "static int password_command(")
        self.assertNotIn('printf("%s', command)
        # 2026-12-21: a confirmacao saiu do desktop e passou para o monitor;
        # o monitor usa o mesmo KDF (SHA-256 iterado com salt) e compara o
        # hash em tempo constante.
        boot2 = (ROOT / "sys/arch/i386/stand/boot/boot2.c").read_text(
            encoding="utf-8", errors="replace")
        bkdf = function_body(boot2, "girotron_pass_kdf(const char *password,")
        self.assertIn("girotron_sha256_update(&ctx, salt, GIROTRON_PASS_SALT_LEN);",
            bkdf)
        self.assertIn("girotron_sha256_update(&ctx, password, strlen(password));",
            bkdf)
        self.assertIn("for (i = 1; i < iterations; i++) {", bkdf)
        check = function_body(boot2, "girotron_pass_check(const char *password)")
        self.assertIn("girotron_pass_kdf(password, girotron_pass_salt,", check)
        self.assertIn("diff |= (unsigned char)(hash[i] ^ girotron_pass_hash[i]);",
            check)

    def test_senha_command_in_shell_and_console(self):
        source = desktop_source()
        shell = function_body(source, "static int shell_builtin_run(")
        self.assertIn('strcmp(cmd, "senha") == 0', shell)
        self.assertIn("password_command(args, report, sizeof(report));",
            shell)
        self.assertIn("$ senha ******", shell)
        self.assertIn('{ "senha", CONSOLE_TOOL_SENHA }', source)
        self.assertIn("CONSOLE_TOOL_SENHA,", source)
        self.assertIn("case CONSOLE_TOOL_SENHA:", source)

    def test_desktop_has_no_lock_screen_anymore(self):
        """2026-12-21: a senha passou para o monitor de arranque."""
        source = desktop_source()
        for retired in ("password_lock_init", "password_lock_poll",
                "password_lock_key", "draw_password_lock",
                "draw_password_splash", "pass_record_load",
                "pass_record_verify", "pass_lock_active",
                "pass_check_pending", "pass_record_present"):
            self.assertNotIn(retired, source)
        startup = function_body(source, "int girotron_desktop(void)")
        self.assertNotIn("password_lock_poll();", startup)
        draw = function_body(source, "static void draw_desktop(void)")
        self.assertNotIn("draw_password_lock", draw)
        key = function_body(source, "static void handle_key(")
        self.assertNotIn("password_lock_key", key)
        mouse = function_body(source, "static void process_mouse_events(")
        self.assertNotIn("pass_lock_active", mouse)

    def test_senha_length_is_validated_on_write(self):
        """2026-12-21: a senha tem de caber no espaco livre do LBA 2
        (512 - 64 = 448); acima disso o comando recusa com mensagem de erro."""
        source = desktop_source()
        self.assertIn("#define PASS_RECORD_HEADER 64U", source)
        self.assertIn(
            "#define PASS_MAX_TEXT (PASS_RECORD_SECTOR - PASS_RECORD_HEADER)",
            source)
        command = function_body(source, "static int password_command(")
        self.assertIn("if (length > PASS_MAX_TEXT) {", command)
        self.assertLess(command.index("if (length > PASS_MAX_TEXT) {"),
            command.index("pass_record_write(text);"))
        self.assertIn("senha demasiado longa", command)
        self.assertIn("(unsigned)PASS_MAX_TEXT);", command)
        # Deixou de truncar em silencio.
        self.assertNotIn("length = sizeof(text) - 1;", command)
        record = function_body(source, "static int pass_record_write(")
        self.assertIn("if (strlen(password) > PASS_MAX_TEXT)", record)
        self.assertIn("return -4;", record)
        self.assertIn("if (code == -4)", command)
        # O console usa o mesmo comando e mostra o mesmo relatorio.
        tool = function_body(source, "static int tool_password(")
        self.assertIn("password_command(argument, report, sizeof(report));",
            tool)
        self.assertIn('printf("%s\\n", report);', tool)

    def test_boot_loader_prompts_password_before_menu(self):
        """2026-12-21: prompt no monitor, ANTES do menu de inicializacao."""
        boot2 = (ROOT / "sys/arch/i386/stand/boot/boot2.c").read_text(
            encoding="utf-8", errors="replace")
        self.assertIn("#define GIROTRON_PASS_LBA 2", boot2)
        self.assertIn(
            "#define GIROTRON_PASS_MAX (GIROTRON_PASS_SECTOR - "
            "GIROTRON_PASS_HEADER)", boot2)
        startup = function_body(boot2,
            "boot2(int biosdev, uint64_t biossector)")
        self.assertIn("girotron_pass_gate();", startup)
        self.assertIn("doboottypemenu();", startup)
        self.assertLess(startup.index("girotron_pass_gate();"),
            startup.index("doboottypemenu();"))
        gate = function_body(boot2, "girotron_pass_gate(void)")
        self.assertIn("if (!girotron_pass_record())", gate)
        self.assertIn("girotron_pass_read(line, sizeof(line), &too_long);",
            gate)
        self.assertIn("girotron_pass_check(line)", gate)
        self.assertIn("senha demasiado longa", gate)
        self.assertIn("GIROTRON_PASS_TRIES", gate)
        self.assertIn("reboot();", gate)
        read = function_body(boot2, "girotron_pass_read(char *out,")
        self.assertIn("getchar_ex()", read)
        self.assertIn("putchar('*');", read)
        self.assertIn("if (length + 1 >= capacity) {", read)

    def test_boot_monitor_reads_only_lba2_and_verifies(self):
        boot2 = (ROOT / "sys/arch/i386/stand/boot/boot2.c").read_text(
            encoding="utf-8", errors="replace")
        record = function_body(boot2, "girotron_pass_record(void)")
        self.assertIn("GIROTRON_PASS_MAGIC", boot2)
        self.assertIn("readsects(&ll, GIROTRON_PASS_LBA, 1, (char *)buf, 0)",
            record)
        self.assertIn("girotron_crc32(buf, 60)", record)
        self.assertIn("memcmp(buf, GIROTRON_PASS_MAGIC, 8)", record)
        self.assertIn("buf[8] != 1 || buf[9] != 1", record)
        self.assertIn("for (dev = 0x80; dev <= 0x83; dev++) {", record)
        # O printf do stand nao suporta largura ("%02x" desalinhava os
        # argumentos: imprimia "LBA 129" em vez de "LBA 2").
        self.assertNotIn("0x%02x", boot2)
        self.assertIn("(disco 0x%x, LBA %d)", record)
        # So' o LBA 2: nao ha' laco sobre LBAs 2..8 nem aviso de presenca.
        self.assertNotIn("GIROTRON_PASS_FIRST_LBA", boot2)
        self.assertNotIn("GIROTRON_PASS_LAST_LBA", boot2)
        self.assertNotIn("registo de senha presente", boot2)

    def test_ohci_serialises_transfers_for_keyboard_and_mouse(self):
        """kbd + rato USB no mesmo OHCI: a tabela periodica do HCCA e' unica e
        ohci_periodic_list_link zera-a; sem trava um apagava o ED do outro."""
        ohci = (ROOT / "minix/drivers/usb/usbd/hcd/ohci/ohci.c").read_text(
            encoding="utf-8", errors="replace")
        self.assertIn("hcd_lock *transfer_lock;", ohci)
        self.assertIn("ohci.transfer_lock = ddekit_sem_init(1);", ohci)
        self.assertIn("ddekit_sem_deinit(ohci.transfer_lock);", ohci)
        run = function_body(ohci, "ohci_run(struct ohci_controller")
        self.assertIn("ddekit_sem_down(controller->transfer_lock);", run)
        self.assertIn("ddekit_sem_up(controller->transfer_lock);", run)
        self.assertIn("goto out;", run)
        # A trava tem de ser tomada antes de tocar no ED/HCCA.
        self.assertLess(run.index("ddekit_sem_down(controller->transfer_lock);"),
            run.index("ed = ohci_ed_at(controller, slot);"))

    def test_boot_monitor_reads_the_record_and_overrides_vesa(self):
        boot2 = (ROOT / "sys/arch/i386/stand/boot/boot2.c").read_text(
            encoding="utf-8", errors="replace")
        self.assertIn('#include "biosdisk_ll.h"', boot2)
        self.assertIn("girotron_vesa_record();", boot2)
        record = function_body(boot2, "girotron_vesa_record(void)")
        self.assertIn("readsects(&ll, 1, 1, (char *)buf, 0)", record)
        self.assertIn('GIROTRON_VESA_MAGIC "GTVESA01"', boot2)
        self.assertIn("vbe_override_set(mode);", record)
        vbe = (ROOT / "sys/arch/i386/stand/lib/vbe.c").read_text(
            encoding="utf-8", errors="replace")
        override = function_body(vbe, "vbe_override_set(const char *mode)")
        self.assertIn("vbe_find_mode((char *)mode)", override)
        self.assertIn("vbe_override_active = 1;", override)
        vesa = function_body(vbe, "command_vesa(char *cmd)")
        self.assertIn("if (vbe_override_active) {", vesa)
        self.assertIn("vbestate.modenum = vbe_override_mode;", vesa)

    def test_bootcfg_locator_handles_a_volume_offset(self):
        source = desktop_source()
        locate = function_body(source, "static int video_bootcfg_locate(")
        self.assertIn("int fd, unsigned int base,", source)
        self.assertIn("base + 16U * VIDEO_BOOTCFG_BLOCK", locate)
        self.assertIn("base + root_extent * VIDEO_BOOTCFG_BLOCK", locate)
        scan = function_body(source, "static int video_bootcfg_scan_iso(")
        self.assertIn('memcmp(buffer + off + 1, "CD001", 5)', scan)
        self.assertIn("256u * 1024u", scan)
        write = function_body(source, "static int video_bootcfg_write(")
        self.assertIn("video_bootcfg_base + extent * VIDEO_BOOTCFG_BLOCK",
            write)
        apply_mode = function_body(source,
            "static int video_bootcfg_apply_mode(")
        self.assertIn("video_bootcfg_base + extent * VIDEO_BOOTCFG_BLOCK",
            apply_mode)
        restore = function_body(source, "static int video_bootcfg_restore(")
        self.assertIn("video_bootcfg_base = video_bootcfg_backup_base;",
            restore)


class RedeAIconeEShell20261221(unittest.TestCase):
    """2026-12-21: o operador pediu a rede no console e o driver ficou "em
    estado de ativacao" -- o icone NET no topo so' tinha dois tons (cinza e
    amarelo, este ultimo pelo /var/run/girotron-inet.started) e nunca ficava
    verde; e a ativacao tambem tem de funcionar pelo Shell."""

    def test_net_indicator_has_four_states(self):
        source = desktop_source()
        self.assertIn("static int net_indicator;", source)
        classify = function_body(source, "static int net_status_classify(")
        self.assertIn('strncmp(status, "A-LIGAR", 7) == 0', classify)
        self.assertIn('strncmp(status, "CONFIGURADO", 11) == 0', classify)
        self.assertIn('strstr(status, "internet=internet")', classify)
        for prefix in ('"SEM-"', '"DRIVER-"', '"INET-"', '"PCI-"',
                       '"CONFIG-"'):
            self.assertIn(prefix, classify)
        # "desativado (a pedido: ...)" que o desktop publica no arranque.
        self.assertIn('strncasecmp(status, "desativad", 9) == 0', classify)

    def test_net_indicator_is_green_only_when_ready(self):
        source = desktop_source()
        body = function_body(source, "static void draw_desktop(void)")
        net = body.index('draw_text(box_x - 76, 10, "NET",')
        block = body[net:net + 320]
        green = block.index("net_indicator == 2 ? rgb(74, 222, 128)")
        red = block.index("net_indicator == 3 ? rgb(248, 113, 113)")
        yellow = block.index("net_indicator == 1 ? rgb(250, 204, 21)")
        grey = block.index("rgb(148, 163, 184), 1);")
        self.assertLess(green, red)
        self.assertLess(red, yellow)
        self.assertLess(yellow, grey)
        self.assertIn('read_status_component("/var/run/girotron-net.status"',
            function_body(source, "static void refresh_started_indicators(void)"))

    def test_net_status_is_not_read_on_every_cycle(self):
        """R3: o ciclo corre a ~50 ms; ler o estado no VFS em cada iteracao
        era o IPC que a regra manda evitar no ciclo."""
        body = function_body(desktop_source(),
            "static void refresh_started_indicators(void)")
        self.assertIn("net_indicator_checked", body)
        self.assertIn("now - net_indicator_checked >= 1", body)
        self.assertIn("now - net_indicator_checked >= 3", body)

    def test_shell_runs_inet_with_feedback(self):
        source = desktop_source()
        shell = function_body(source, "static int shell_builtin_run(")
        self.assertIn('strcmp(cmd, "inet") == 0', shell)
        self.assertIn('strcmp(cmd, "rede") == 0', shell)
        self.assertIn("net_activate();", shell)
        self.assertIn("/var/run/girotron-net.status", shell)
        self.assertIn("verde=pronta", shell)

    def test_net_activate_logs_a_pending_lock(self):
        body = function_body(desktop_source(), "static void net_activate(void)")
        self.assertIn("rede: pedido ignorado (ativacao ja em", body)
        self.assertIn("lock de %ld s", body)


if __name__ == "__main__":
    unittest.main()