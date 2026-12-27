#!/usr/bin/env python3
"""ABNT2 no desktop: glifos acentuados (Latin-1) + mapa de teclado ABNT2.

Problema: a tabela font[] e ASCII (5x7) e key_to_char() mapeava o teclado US.
Num teclado ABNT2 (portugues) isso poe o teclado a escrever errado (a tecla do
'c' com cedilha escrevia ';', o '[' escrevia ']', etc.) e nao havia acentos.

Solucao (sem redesenhar a fonte e sem mudar os buffers de texto):
  * a codificacao passa a ser Latin-1 (1 byte por caracter), pelo que
    strlen/copias continuam validos;
  * cada letra acentuada e composta em render_glyph() a partir do glifo base
    (o corpo das minusculas comeca na linha 2, portanto as linhas 0-1 ficam
    livres para o diacritico; o 'c'/'C' com cedilha sobe uma linha);
  * key_to_char() passa a ser o mapa ABNT2 com Shift, AltGr e acentos mortos.

Uso: python3 _tools/tmp-patch-abnt2.py <girotron_desktop.c>
"""
import sys

PATH = sys.argv[1]
EDITS = []

# ---------------------------------------------------------------- B1: glifos
GLYPHS = '''};

/*
 * ABNT2: acentos, cedilha e as posicoes do teclado portugues.
 *
 * A tabela font[] e ASCII (5x7) e desenhar 25 glifos a mao seria um risco
 * (nao ha como conferi-los sem ecra). Em vez disso cada letra acentuada e
 * composta aqui a partir do glifo base:
 *
 *   - o corpo das minisculas comeca na linha 2, portanto as linhas 0 e 1
 *     ficam livres para o diacritico (agudo, crase, til, circunflexo, trema);
 *   - o 'c' e o 'C' com cedilha sobem uma linha (>>1) para abrir a linha 6 a
 *     cedilha;
 *   - as maiusculas acentuadas (A/E/I/O/U) sao desenhadas sem acento: o corpo
 *     delas ocupa as 7 linhas e o diacritico iria sobrepor-se-lhe. Fica
 *     registado como limitacao da fonte de 5x7.
 *
 * A codificacao e Latin-1 (1 byte por caracter) para que os buffers de texto
 * do desktop (e o strlen) continuem exatamente como estavam.
 */
enum abnt2_mark {
    ABNT2_MARK_NONE,
    ABNT2_MARK_ACUTE,      /* agudo        */
    ABNT2_MARK_GRAVE,      /* crase        */
    ABNT2_MARK_TILDE,      /* til          */
    ABNT2_MARK_CIRC,       /* circunflexo  */
    ABNT2_MARK_TREMA,      /* trema        */
    ABNT2_MARK_CEDILHA     /* cedilha      */
};

struct abnt2_composed {
    unsigned char base;
    unsigned char mark;
};

static const struct abnt2_composed abnt2_composed[256] = {
    [0xC0] = {'A', ABNT2_MARK_NONE},    /* A grave     */
    [0xC1] = {'A', ABNT2_MARK_NONE},    /* A agudo     */
    [0xC2] = {'A', ABNT2_MARK_NONE},    /* A circ.     */
    [0xC3] = {'A', ABNT2_MARK_NONE},    /* A til       */
    [0xC7] = {'C', ABNT2_MARK_CEDILHA}, /* C cedilha   */
    [0xC9] = {'E', ABNT2_MARK_NONE},    /* E agudo     */
    [0xCA] = {'E', ABNT2_MARK_NONE},    /* E circ.     */
    [0xCD] = {'I', ABNT2_MARK_NONE},    /* I agudo     */
    [0xD3] = {'O', ABNT2_MARK_NONE},    /* O agudo     */
    [0xD4] = {'O', ABNT2_MARK_NONE},    /* O circ.     */
    [0xD5] = {'O', ABNT2_MARK_NONE},    /* O til       */
    [0xDA] = {'U', ABNT2_MARK_NONE},    /* U agudo     */
    [0xDC] = {'U', ABNT2_MARK_NONE},    /* U trema     */
    [0xE0] = {'a', ABNT2_MARK_GRAVE},   /* a grave     */
    [0xE1] = {'a', ABNT2_MARK_ACUTE},   /* a agudo     */
    [0xE2] = {'a', ABNT2_MARK_CIRC},    /* a circ.     */
    [0xE3] = {'a', ABNT2_MARK_TILDE},   /* a til       */
    [0xE7] = {'c', ABNT2_MARK_CEDILHA}, /* c cedilha   */
    [0xE9] = {'e', ABNT2_MARK_ACUTE},   /* e agudo     */
    [0xEA] = {'e', ABNT2_MARK_CIRC},    /* e circ.     */
    [0xED] = {'i', ABNT2_MARK_ACUTE},   /* i agudo     */
    [0xF3] = {'o', ABNT2_MARK_ACUTE},   /* o agudo     */
    [0xF4] = {'o', ABNT2_MARK_CIRC},    /* o circ.     */
    [0xF5] = {'o', ABNT2_MARK_TILDE},   /* o til       */
    [0xFA] = {'u', ABNT2_MARK_ACUTE},   /* u agudo     */
    [0xFC] = {'u', ABNT2_MARK_TREMA}    /* u trema     */
};

/*
 * Diacriticos em bits de linha (1U << linha; a linha 0 e o topo). A cedilha
 * usa a linha 6 porque o corpo da letra sobe uma linha nesse caso.
 */
static const uint8_t abnt2_marks[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00},   /* NONE     */
    {0x02, 0x03, 0x01, 0x00, 0x00},   /* agudo    */
    {0x00, 0x01, 0x03, 0x02, 0x00},   /* crase    */
    {0x03, 0x03, 0x02, 0x02, 0x00},   /* til      */
    {0x00, 0x02, 0x01, 0x02, 0x00},   /* circ.    */
    {0x00, 0x02, 0x00, 0x02, 0x00},   /* trema    */
    {0x00, 0x40, 0x40, 0x20, 0x00}    /* cedilha  */
};

/*
 * Glifo de um caracter (5 colunas de 7 linhas). Aceita ASCII e os caracteres
 * Latin-1 compostos; o resto sai como '?' (nunca um indice fora da tabela).
 */
static void render_glyph(unsigned char ch, uint8_t out[5])
{
    const struct abnt2_composed *composed;
    int col;

    if (ch >= 128) {
        composed = &abnt2_composed[ch];
        if (composed->base == 0) {
            ch = '?';
        } else {
            for (col = 0; col < 5; col++)
                out[col] = font[composed->base][col];
            if (composed->mark == ABNT2_MARK_CEDILHA) {
                for (col = 0; col < 5; col++)
                    out[col] = (uint8_t)(out[col] >> 1);
            }
            if (composed->mark != ABNT2_MARK_NONE) {
                for (col = 0; col < 5; col++)
                    out[col] |= abnt2_marks[composed->mark][col];
            }
            return;
        }
    }
    if (ch < 32)
        ch = '?';
    for (col = 0; col < 5; col++)
        out[col] = font[ch][col];
}'''

EDITS.append((
    "glifos Latin-1 compostos",
    "    ['\\\\'] = {0x02, 0x04, 0x08, 0x10, 0x20}\n};",
    "    ['\\\\'] = {0x02, 0x04, 0x08, 0x10, 0x20}\n" + GLYPHS,
))

# ------------------------------------------------------------- B2: draw_text
EDITS.append((
    "draw_text desenha glifos compostos",
    "        if (ch < 32 || ch >= 128)\n"
    "            ch = '?';\n"
    "        else\n"
    "            ch = (unsigned char)toupper(ch);\n"
    "        for (col = 0; col < 5; col++) {\n"
    "            int row;\n"
    "            for (row = 0; row < 7; row++) {\n"
    "                if (font[ch][col] & (1U << row))\n"
    "                    fill_rect(x + col * scale, y + row * scale,\n"
    "                        scale, scale, color);\n"
    "            }\n"
    "        }\n",
    "        uint8_t glyph_text[5];\n"
    "\n"
    "        /* ABNT2: as letras acentuadas (Latin-1) sao compostas em\n"
    "         * render_glyph(); draw_text preserva o maiusculas/minusculas\n"
    "         * apenas no ASCII porque as maiusculas acentuadas nao tem\n"
    "         * espaco para o diacritico nesta fonte de 5x7. */\n"
    "        if (ch < 128)\n"
    "            ch = (unsigned char)toupper(ch);\n"
    "        render_glyph(ch, glyph_text);\n"
    "        for (col = 0; col < 5; col++) {\n"
    "            int row;\n"
    "            for (row = 0; row < 7; row++) {\n"
    "                if (glyph_text[col] & (1U << row))\n"
    "                    fill_rect(x + col * scale, y + row * scale,\n"
    "                        scale, scale, color);\n"
    "            }\n"
    "        }\n",
))

# --------------------------------------------------------- B3: draw_text_raw
EDITS.append((
    "draw_text_raw desenha glifos compostos",
    "        if (ch < 32 || ch >= 128)\n"
    "            ch = '?';\n"
    "        for (col = 0; col < 5; col++) {\n"
    "            int row;\n"
    "            for (row = 0; row < 7; row++) {\n"
    "                if (font[ch][col] & (1U << row))\n"
    "                    fill_rect(x + col * scale, y + row * scale,\n"
    "                        scale, scale, color);\n"
    "            }\n"
    "        }\n",
    "        uint8_t glyph_raw[5];\n"
    "\n"
    "        /* ABNT2: glifos Latin-1 compostos (ver render_glyph()). */\n"
    "        render_glyph(ch, glyph_raw);\n"
    "        for (col = 0; col < 5; col++) {\n"
    "            int row;\n"
    "            for (row = 0; row < 7; row++) {\n"
    "                if (glyph_raw[col] & (1U << row))\n"
    "                    fill_rect(x + col * scale, y + row * scale,\n"
    "                        scale, scale, color);\n"
    "            }\n"
    "        }\n",
))

# ---------------------------------------------------- B4: key_to_char ABNT2
OLD_KEY_TO_CHAR = """static char key_to_char(uint16_t code)
{
    if (code >= INPUT_KEY_A && code <= INPUT_KEY_Z)
        return (char)('a' + code - INPUT_KEY_A);
    if (code >= INPUT_KEY_1 && code <= INPUT_KEY_0) {
        if (code == INPUT_KEY_0)
            return '0';
        return (char)('1' + code - INPUT_KEY_1);
    }
    switch (code) {
    case INPUT_KEY_SPACEBAR: return ' ';
    case INPUT_KEY_DASH: return '-';
    case INPUT_KEY_PERIOD: return '.';
    case INPUT_KEY_SLASH: return '/';
    case INPUT_KEY_EQUAL: return '=';
    case INPUT_KEY_COMMA: return ',';
    case INPUT_KEY_SEMICOLON: return ';';
    case INPUT_KEY_APOSTROPH: return '\\'';
    case INPUT_KEY_GRAVE_ACCENT: return '`';
    case INPUT_KEY_OPEN_BRACKET: return '[';
    case INPUT_KEY_CLOSE_BRACKET: return ']';
    case INPUT_KEY_BACKSLASH: return '\\\\';
    default: return '\\0';
    }
}"""

with open("_tools/tmp-abnt2-block.c", "r", encoding="utf-8") as block_file:
    ABNT2_BLOCK = block_file.read().rstrip("\n") + "\n"

EDITS.append(("key_to_char passa a ABNT2", OLD_KEY_TO_CHAR, ABNT2_BLOCK))

# ------------------------------------------------- B5: modificadores no teclado
EDITS.append((
    "handle_key segue Shift/Caps/AltGr (ABNT2)",
    "    /* ALT nao faz nada sozinho, mas e preciso saber que esta premido: o\n"
    "     * ALT+TAB permuta as janelas abertas. */\n"
    "    if (event->code == INPUT_KEY_LEFT_ALT ||\n"
    "        event->code == INPUT_KEY_RIGHT_ALT) {\n",
    "    /*\n"
    "     * ABNT2: o mapa de teclado precisa do estado dos modificadores (ver\n"
    "     * abnt2_base_char). O Shift e o Caps Lock decidem a caixa da letra e\n"
    "     * o AltGr abre a camada extra; o Alt direito conta para os dois,\n"
    "     * porque em teclados ABNT2 e ele que faz de AltGr.\n"
    "     */\n"
    "    if (event->code == INPUT_KEY_LEFT_SHIFT ||\n"
    "        event->code == INPUT_KEY_RIGHT_SHIFT) {\n"
    "        shift_down = event->value == INPUT_PRESS;\n"
    "        return;\n"
    "    }\n"
    "    if (event->code == INPUT_KEY_CAPS_LOCK) {\n"
    "        if (event->value == INPUT_PRESS)\n"
    "            caps_lock = !caps_lock;\n"
    "        return;\n"
    "    }\n"
    "    if (event->code == INPUT_KEY_RIGHT_ALT) {\n"
    "        altgr_down = event->value == INPUT_PRESS;\n"
    "        alt_down = event->value == INPUT_PRESS;\n"
    "        return;\n"
    "    }\n"
    "    /* Backspace cancela um acento morto pendente. */\n"
    "    if (event->value == INPUT_PRESS &&\n"
    "        event->code == INPUT_KEY_BACKSPACE)\n"
    "        abnt2_dead_accent = ABNT2_DEAD_NONE;\n"
    "    /* ALT nao faz nada sozinho, mas e preciso saber que esta premido: o\n"
    "     * ALT+TAB permuta as janelas abertas. */\n"
    "    if (event->code == INPUT_KEY_LEFT_ALT ||\n"
    "        event->code == INPUT_KEY_RIGHT_ALT) {\n",
))

source = open(PATH, "r", encoding="utf-8", errors="surrogateescape").read()
for label, old, new in EDITS:
    if new in source:
        print("ja aplicado: %s" % label)
        continue
    if source.count(old) != 1:
        raise SystemExit("FALHA %s: %d ocorrencias" % (label, source.count(old)))
    source = source.replace(old, new, 1)
    print("aplicado: %s" % label)

open(PATH, "w", encoding="utf-8", errors="surrogateescape").write(source)
print("ok: %s" % PATH)
