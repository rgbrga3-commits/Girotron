#!/usr/bin/env python3
"""Anexa o bloco Associacoes (parte B: desenho/teclas) ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
static void draw_assoc(struct app_window *window)
{
    int x = window->x + 20;
    int y = window->y + TITLE_HEIGHT + 52;
    int panel_w = window->width - 40;
    int i;
    util_draw_header(window,
        "ASSOCIACOES DE FICHEIROS (extensao -> programa)");
    draw_text(x, y, "EXTENSAO:", rgb(148, 163, 184), 1);
    fill_round_rect(x + 90, y - 4, 170, 20, 4, rgb(254, 249, 195));
    draw_text(x + 98, y, window->util_ext, rgb(15, 23, 42), 1);
    draw_text(x + 280, y, "PROGRAMA:", rgb(148, 163, 184), 1);
    fill_round_rect(x + 350, y - 4, panel_w - 360, 20, 4, rgb(191, 219, 254));
    draw_text(x + 358, y, window->util_prog, rgb(15, 23, 42), 1);
    draw_button(x, y + 24, 130, 24, "ASSOCIAR", rgb(22, 163, 74));
    draw_button(x + 140, y + 24, 160, 24, "GUARDAR (FAT)", rgb(37, 99, 235));
    fill_round_rect(x, y + 58, panel_w, window->height - 190, 6,
        rgb(15, 23, 42));
    if (assoc_count == 0) {
        draw_text(x + 12, y + 70,
            "Sem associacoes. Ex.: ext wav, prog /usr/bin/player",
            rgb(148, 163, 184), 1);
    }
    for (i = window->util_scroll;
         i < assoc_count && i < window->util_scroll + UTIL_ROWS; i++) {
        char line[200];
        uint32_t color = (i == window->util_selected)
            ? rgb(251, 191, 36) : rgb(163, 230, 53);
        snprintf(line, sizeof(line), "%s -> %s",
            assoc_entries[i].ext, assoc_entries[i].prog);
        draw_text(x + 12, y + 70 + (i - window->util_scroll) * 16,
            line, color, 1);
    }
    draw_text(x, window->y + window->height - 34,
        "TAB alterna ext/prog/lista  ENTER associa  F5 guarda na FAT  ESC fecha",
        rgb(56, 189, 248), 1);
}

static void assoc_key(struct app_window *window,
    const struct input_event *event)
{
    char ch = 0;
    if (event->value != INPUT_PRESS) return;
    if (event->code == INPUT_KEY_ESCAPE) { util_close_window(window); return; }
    if (event->code == INPUT_KEY_TAB) {
        window->util_focus = (window->util_focus + 1) % 3; return;
    }
    if (event->code == INPUT_KEY_F5) { assoc_save_all(window); return; }
    if (window->util_focus == 2) {
        if (event->code == INPUT_KEY_UP_ARROW && window->util_selected > 0)
            window->util_selected--;
        else if (event->code == INPUT_KEY_DOWN_ARROW &&
                 window->util_selected + 1 < assoc_count)
            window->util_selected++;
        else if (event->code == INPUT_KEY_ENTER)
            assoc_apply(window);
        return;
    }
    if (event->code == INPUT_KEY_ENTER) {
        assoc_apply(window);
        window->util_focus = 2;
        return;
    }
    if (event->code == INPUT_KEY_BACKSPACE) {
        if (window->util_focus == 0 && window->util_ext_len > 0)
            window->util_ext[--window->util_ext_len] = '\0';
        else if (window->util_focus == 1 && window->util_prog_len > 0)
            window->util_prog[--window->util_prog_len] = '\0';
        return;
    }
    ch = llm_event_char(event);
    if (ch == 0) return;
    if (window->util_focus == 0) {
        if (window->util_ext_len < sizeof(window->util_ext) - 1) {
            window->util_ext[window->util_ext_len++] =
                (char)tolower((unsigned char)ch);
            window->util_ext[window->util_ext_len] = '\0';
        }
    } else if (window->util_focus == 1 &&
               window->util_prog_len < sizeof(window->util_prog) - 1) {
        window->util_prog[window->util_prog_len++] = ch;
        window->util_prog[window->util_prog_len] = '\0';
    }
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "static void draw_assoc(struct app_window *window)\n{" in data:
    raise SystemExit("draw_assoc (definicao) ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("parte B anexada; linhas:", (data + BLOCK).count("\n"))
