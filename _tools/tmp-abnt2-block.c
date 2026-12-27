/*
 * ===================== ABNT2 (teclado portugues/brasileiro) ==============
 *
 * O desktop recebe keycodes USB (INPUT_KEY_*) e tradu-los em caracteres. O
 * mapa anterior era o US, e num teclado ABNT2 isso trocava sete teclas:
 *
 *      US [ {   ->   agudo / crase        US ] }  ->  [ {
 *      US \ |   ->   ] }                  US ; :  ->  c com cedilha
 *      US ' "   ->   til / circunflexo    US ` ~  ->  ' "
 *      Non-US \ and | (0x64)              ->  \ |
 *
 * As teclas de acento sao MORTAS: ficam pendentes e compoem a letra seguinte
 * (agudo + a = a com agudo). Shift alterna a variante da tecla, Caps Lock so
 * afecta letras e AltGr da os caracteres que o ABNT2 traz nessa camada (por
 * agora / e ?, porque a fonte de 5x7 nao tem glifo para os restantes).
 *
 * Os caracteres acentuados usam Latin-1 (1 byte, como o resto do texto) e sao
 * desenhados por render_glyph().
 */
enum abnt2_dead {
    ABNT2_DEAD_NONE = 0,
    ABNT2_DEAD_ACUTE,      /* tecla do agudo (0x2F sem Shift)       */
    ABNT2_DEAD_GRAVE,      /* tecla da crase (0x2F com Shift)       */
    ABNT2_DEAD_TILDE,      /* tecla do til (0x34 sem Shift)         */
    ABNT2_DEAD_CIRC,       /* tecla do circunflexo (0x34 com Shift) */
    ABNT2_DEAD_TREMA       /* Shift+6 no ABNT2                      */
};

static int shift_down;
static int altgr_down;
static int caps_lock;
static int abnt2_dead_accent;

/* Caracter de uma tecla, antes de aplicar um acento pendente. */
static char abnt2_base_char(uint16_t code)
{
    if (code >= INPUT_KEY_A && code <= INPUT_KEY_Z) {
        int upper = shift_down ^ (caps_lock != 0);

        return (char)((upper ? 'A' : 'a') + code - INPUT_KEY_A);
    }
    if (code >= INPUT_KEY_1 && code <= INPUT_KEY_0) {
        static const char digits[] = "1234567890";
        static const char shifted_digits[] = "!@#$%&*()";
        int index = code == INPUT_KEY_0 ? 9 : (int)(code - INPUT_KEY_1);

        if (index == 5) {
            /* ABNT2: a tecla 6 tem o trema no Shift (6 e trema). */
            if (shift_down) {
                abnt2_dead_accent = ABNT2_DEAD_TREMA;
                return '\0';
            }
            return '6';
        }
        return shift_down ? shifted_digits[index] : digits[index];
    }
    switch (code) {
    case INPUT_KEY_SPACEBAR: return ' ';
    case INPUT_KEY_DASH: return shift_down ? '_' : '-';
    case INPUT_KEY_EQUAL: return shift_down ? '+' : '=';
    /* ABNT2: a tecla do agudo/crase (US abre-parentesis-retangular). */
    case INPUT_KEY_OPEN_BRACKET:
        abnt2_dead_accent = shift_down ? ABNT2_DEAD_GRAVE : ABNT2_DEAD_ACUTE;
        return '\0';
    case INPUT_KEY_CLOSE_BRACKET: return shift_down ? '{' : '[';
    case INPUT_KEY_BACKSLASH: return shift_down ? '}' : ']';
    /* ABNT2: c com cedilha na tecla do ponto-e-virgula do US. */
    case INPUT_KEY_SEMICOLON: return (char)(shift_down ? 0xC7 : 0xE7);
    /* ABNT2: a tecla do til/circunflexo (US apostrofo/aspas). */
    case INPUT_KEY_APOSTROPH:
        abnt2_dead_accent = shift_down ? ABNT2_DEAD_CIRC : ABNT2_DEAD_TILDE;
        return '\0';
    /* ABNT2: a tecla do apostrofo/aspas (US crase/til). */
    case INPUT_KEY_GRAVE_ACCENT: return shift_down ? '"' : '\'';
    /* ABNT2: a barra invertida (Keyboard Non-US backslash and bar). */
    case INPUT_KEY_EUROPE_2: return shift_down ? '|' : '\\';
    case INPUT_KEY_COMMA: return shift_down ? '<' : ',';
    case INPUT_KEY_PERIOD: return shift_down ? '>' : '.';
    case INPUT_KEY_SLASH: return shift_down ? '?' : '/';
    default: break;
    }
    return '\0';
}

/* Aplica o acento pendente a um caracter base (devolve '\0' se nao compoe). */
static char abnt2_compose(char base)
{
    switch (abnt2_dead_accent) {
    case ABNT2_DEAD_ACUTE:
        switch (base) {
        case 'a': return (char)0xE1; case 'A': return (char)0xC1;
        case 'e': return (char)0xE9; case 'E': return (char)0xC9;
        case 'i': return (char)0xED; case 'I': return (char)0xCD;
        case 'o': return (char)0xF3; case 'O': return (char)0xD3;
        case 'u': return (char)0xFA; case 'U': return (char)0xDA;
        case 'c': return (char)0xE7; case 'C': return (char)0xC7;
        default: break;
        }
        break;
    case ABNT2_DEAD_GRAVE:
        switch (base) {
        case 'a': return (char)0xE0; case 'A': return (char)0xC0;
        case 'e': return (char)0xE8; case 'E': return (char)0xC8;
        case 'i': return (char)0xEC; case 'I': return (char)0xCC;
        case 'o': return (char)0xF2; case 'O': return (char)0xD2;
        case 'u': return (char)0xF9; case 'U': return (char)0xD9;
        default: break;
        }
        break;
    case ABNT2_DEAD_TILDE:
        switch (base) {
        case 'a': return (char)0xE3; case 'A': return (char)0xC3;
        case 'o': return (char)0xF5; case 'O': return (char)0xD5;
        default: break;
        }
        break;
    case ABNT2_DEAD_CIRC:
        switch (base) {
        case 'a': return (char)0xE2; case 'A': return (char)0xC2;
        case 'e': return (char)0xEA; case 'E': return (char)0xCA;
        case 'i': return (char)0xEE; case 'I': return (char)0xCE;
        case 'o': return (char)0xF4; case 'O': return (char)0xD4;
        case 'u': return (char)0xFB; case 'U': return (char)0xDB;
        default: break;
        }
        break;
    case ABNT2_DEAD_TREMA:
        switch (base) {
        case 'u': return (char)0xFC; case 'U': return (char)0xDC;
        default: break;
        }
        break;
    default:
        break;
    }
    /* Acento morto seguido de espaco: sai o proprio acento (como no Windows). */
    if (base == ' ') {
        switch (abnt2_dead_accent) {
        case ABNT2_DEAD_ACUTE: return '\'';
        case ABNT2_DEAD_GRAVE: return '`';
        case ABNT2_DEAD_TILDE: return '~';
        case ABNT2_DEAD_CIRC: return '^';
        default: break;
        }
    }
    return '\0';
}

static char key_to_char(uint16_t code)
{
    char base;
    char composed;

    /* AltGr: camada extra do ABNT2 (so o que a fonte de 5x7 sabe desenhar). */
    if (altgr_down) {
        switch (code) {
        case INPUT_KEY_Q: return '/';
        case INPUT_KEY_W: return '?';
        default: return '\0';
        }
    }
    base = abnt2_base_char(code);
    if (base == '\0')
        return '\0';
    if (abnt2_dead_accent != ABNT2_DEAD_NONE) {
        composed = abnt2_compose(base);
        abnt2_dead_accent = ABNT2_DEAD_NONE;
        if (composed != '\0')
            return composed;
    }
    return base;
}
