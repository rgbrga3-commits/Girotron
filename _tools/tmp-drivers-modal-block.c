/* ==================== Modal de drivers (CTRL+ALT+U) ======================
 *
 * Janela modal para ver e gerir os drivers de dispositivos sem sair da
 * interface. Le o que o sistema ja publica (os /var/run/girotron-*.status, o
 * girotron-hdc.log e o devmand-debug.log) e oferece tres acoes:
 *
 *   RELER   - volta a ler o estado (nunca escreve no disco)
 *   ENTRADA - reabre /dev/kbdmux e /dev/mousemux sem reiniciar o desktop
 *             (ver PRINCIPIO-DA-INTERFACE.md: a entrada e importante e nunca
 *             bloqueante)
 *   FECHAR  - sai da modal
 *
 * E tambem o lugar onde a politica de controladores fica visivel: diz qual
 * HCD ficou ativo e avisa quando o teclado/rato podem estar a vir so da
 * emulacao PS/2 do BIOS (o que explica o teclado que morre quando o driver
 * toma o EHCI -- ver _tools/resalvas-intel-amd.md, secao 8).
 */
#define DRIVERS_MODAL_LINES 14
#define DRIVERS_MODAL_ACTIONS 3

static int drivers_modal_active;
static int drivers_modal_focus;
static int drivers_modal_lines;
static char drivers_modal_text[DRIVERS_MODAL_LINES][80];
static const char *const drivers_modal_actions[DRIVERS_MODAL_ACTIONS] = {
    "RELER", "ENTRADA", "FECHAR"
};

static void drivers_modal_add(const char *format, ...)
{
    va_list args;

    if (drivers_modal_lines >= DRIVERS_MODAL_LINES)
        return;
    va_start(args, format);
    vsnprintf(drivers_modal_text[drivers_modal_lines],
        sizeof(drivers_modal_text[0]), format, args);
    va_end(args);
    drivers_modal_lines++;
}

static void drivers_modal_add_component(const char *label, const char *path)
{
    char status[64];

    read_status_component(path, status, sizeof(status));
    drivers_modal_add("%-8s: %s", label, status[0] != '\0' ? status :
        "(sem ficheiro)");
}

/*
 * Conta linhas de um ficheiro que contenham uma marca (o devmand-debug.log e
 * o diario dos drivers). Devolve -1 e o errno quando o ficheiro nao existe.
 */
static int drivers_modal_count(const char *path, const char *needle, int *error)
{
    FILE *file;
    char line[256];
    int count = 0;

    *error = 0;
    file = fopen(path, "r");
    if (file == NULL) {
        *error = errno;
        return -1;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strstr(line, needle) != NULL)
            count++;
    }
    fclose(file);
    return count;
}

/* Ultima linha do diario do USB que contenha a marca (o HCD ativo). */
static void drivers_modal_last_line(const char *path, const char *needle,
    char *out, size_t capacity)
{
    FILE *file;
    char line[256];

    out[0] = '\0';
    file = fopen(path, "r");
    if (file == NULL)
        return;
    while (fgets(line, sizeof(line), file) != NULL) {
        char *found = strstr(line, needle);

        if (found == NULL)
            continue;
        found += strlen(needle);
        while (*found == ' ' || *found == ':')
            found++;
        snprintf(out, capacity, "%s", found);
    }
    fclose(file);
}

static void drivers_modal_refresh(void)
{
    char hcd[64];
    int error;
    int matched;
    int launched;

    drivers_modal_lines = 0;
    drivers_modal_add("Drivers de dispositivos (CTRL+ALT+U)");
    drivers_modal_add_component("USB", "/var/run/girotron-usb.status");
    drivers_modal_add_component("PCI", "/var/run/girotron-pci.status");
    drivers_modal_add_component("ENTRADA", "/var/run/girotron-input.status");
    drivers_modal_add_component("PCKBD", "/var/run/girotron-pckbd.status");
    drivers_modal_add_component("HDC", "/var/run/girotron-hdc-boot.status");

    drivers_modal_last_line("/var/run/girotron-hdc.log",
        "active host controller", hcd, sizeof(hcd));
    drivers_modal_add("HCD ativo: %s", hcd[0] != '\0' ? hcd : "(o usbd ainda nao publicou)");

    matched = drivers_modal_count("/var/run/devmand-debug.log",
        "matched for", &error);
    launched = drivers_modal_count("/var/run/devmand-debug.log",
        "launched driver", &error);
    if (matched < 0)
        drivers_modal_add("devman: sem /var/run/devmand-debug.log");
    else
        drivers_modal_add("devman: interfaces=%d drivers lancados=%d",
            matched, launched > 0 ? launched : 0);

    drivers_modal_add("kbdmux=%s mousemux=%s",
        access("/dev/kbdmux", R_OK) == 0 ? "ok" : "ausente",
        access("/dev/mousemux", R_OK) == 0 ? "ok" : "ausente");
    drivers_modal_add("usb_keyboard=%s usb_mouse=%s",
        access("/dev/usb_keyboard0", R_OK) == 0 ? "ok" : "ausente",
        access("/dev/usb_mouse0", R_OK) == 0 ? "ok" : "ausente");
    drivers_modal_add("usb_disk0=%s usb_disk2=%s",
        access("/dev/usb_disk0", R_OK) == 0 ? "ok" : "ausente",
        access("/dev/usb_disk2", R_OK) == 0 ? "ok" : "ausente");
    drivers_modal_add("pedido USB=%s",
        access("/var/run/girotron-usb.request", F_OK) == 0 ? "pendente" :
        "nenhum");
    drivers_modal_add(" ");
    drivers_modal_add("Se o HCD ativo for ehci/ohci, o BIOS deixa de emular");
    drivers_modal_add("o PS/2: se kbdmux/mousemux ficarem ausentes, use");
    drivers_modal_add("ENTRADA (ou ligue um teclado USB) -- a interface");
    drivers_modal_add("nunca fecha por falta de entrada.");
}

static void drivers_modal_open(void)
{
    drivers_modal_refresh();
    drivers_modal_active = 1;
    drivers_modal_focus = 0;
    dirty = 1;
    desktop_boot_log("modal de drivers aberta (CTRL+ALT+U)");
}

static void drivers_modal_run_action(void)
{
    switch (drivers_modal_focus) {
    case 0:
        drivers_modal_refresh();
        dirty = 1;
        break;
    case 1:
        /* Repor entrada: fecha e reabre, para nao ficar um fd morto. */
        close_input_devices();
        (void)open_input_devices();
        drivers_modal_refresh();
        desktop_boot_log("modal de drivers: entrada reposta "
            "(teclado=%s rato=%s)",
            keyboard_fd >= 0 ? "aberto" : "ausente",
            mouse_fd >= 0 ? "aberto" : "ausente");
        dirty = 1;
        break;
    default:
        drivers_modal_active = 0;
        dirty = 1;
        break;
    }
}

/* Devolve 1 quando consumiu a tecla (a modal engole a entrada enquanto aberta). */
static int drivers_modal_key(const struct input_event *event)
{
    if (!drivers_modal_active)
        return 0;
    if (event->value != INPUT_PRESS)
        return 1;
    switch (event->code) {
    case INPUT_KEY_ESCAPE:
    case INPUT_KEY_F10:
        drivers_modal_active = 0;
        dirty = 1;
        return 1;
    case INPUT_KEY_TAB:
    case INPUT_KEY_RIGHT_ARROW:
    case INPUT_KEY_DOWN_ARROW:
        drivers_modal_focus = (drivers_modal_focus + 1) %
            DRIVERS_MODAL_ACTIONS;
        dirty = 1;
        return 1;
    case INPUT_KEY_LEFT_ARROW:
    case INPUT_KEY_UP_ARROW:
        drivers_modal_focus = (drivers_modal_focus +
            DRIVERS_MODAL_ACTIONS - 1) % DRIVERS_MODAL_ACTIONS;
        dirty = 1;
        return 1;
    case INPUT_KEY_ENTER:
        drivers_modal_run_action();
        return 1;
    case INPUT_KEY_R:
        drivers_modal_refresh();
        dirty = 1;
        return 1;
    default:
        return 1;
    }
}

static void draw_drivers_modal(void)
{
    int box_w = 600;
    int box_h = 300;
    int x;
    int y;
    int i;
    int button_y;

    if (!drivers_modal_active)
        return;
    if (box_w > (int)screen_width - 20)
        box_w = (int)screen_width - 20;
    if (box_h > (int)screen_height - 40)
        box_h = (int)screen_height - 40;
    x = ((int)screen_width - box_w) / 2;
    y = ((int)screen_height - box_h) / 2;
    if (y < 30)
        y = 30;

    /* Sombra/borda para destacar o modal do resto do ecra. */
    fill_round_rect(x - 3, y - 3, box_w + 6, box_h + 6, WINDOW_RADIUS + 2,
        rgb(15, 23, 42));
    fill_round_rect(x, y, box_w, box_h, WINDOW_RADIUS, rgb(255, 255, 255));
    draw_text(x + 18, y + 12, "DRIVERS DE DISPOSITIVOS", rgb(15, 23, 42), 2);
    for (i = 0; i < drivers_modal_lines; i++)
        draw_text(x + 18, y + 40 + i * 15, drivers_modal_text[i],
            i == 0 ? rgb(37, 99, 235) : rgb(51, 65, 85), 1);

    button_y = y + box_h - 40;
    for (i = 0; i < DRIVERS_MODAL_ACTIONS; i++) {
        int bx = x + 18 + i * 138;
        uint32_t color = i == drivers_modal_focus ? rgb(37, 99, 235) :
            rgb(71, 85, 105);

        draw_button(bx, button_y, 126, 28, drivers_modal_actions[i], color);
        if (i == drivers_modal_focus)
            draw_focus_outline(bx - 3, button_y - 3, 132, 34,
                rgb(37, 99, 235));
    }
    draw_text(x + 18 + 3 * 138, button_y + 10,
        "TAB/setas escolhem, ENTER confirma, ESC fecha",
        rgb(100, 116, 139), 1);
}
