#!/usr/bin/env python3
"""Gera tmp-jpeg-dump.c: igual ao harness, mas com a funcao decode_scan
instrumentada para escrever os coeficientes desquantizados de cada bloco
(mesmo formato do tmp_jpeg_ref.py). Uso de ensaio, 2026-12-19."""
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / "minix" / "commands" / "girotron" / "girotron_desktop.c"
OUT = HERE / "tmp-jpeg-dump.c"

START = "/*\n * JPEG baseline (2026-12-19, S21)"
END = "/*\n * Abre `item` no visor de imagem"

text = SRC.read_text(encoding="utf-8")
a = text.index(START)
b = text.index(END, a)
block = text[a:b]

old = """                    block[0] = (short)(c->pred * (int)j->qt[c->tq][0]);
                    k = 1;"""
new = """                    block[0] = (short)(c->pred * (int)j->qt[c->tq][0]);
                    fprintf(stderr, "DUMP %d %d %d dc=%d", c->id, bx, by,
                        block[0]);
                    k = 1;"""
assert old in block
block = block.replace(old, new, 1)

old = """                        block[natural] = (short)(
                            eolite_jpeg_extend(eolite_jpeg_bits(j, s), s) *
                            (int)j->qt[c->tq][natural]);
                        k++;"""
new = """                        block[natural] = (short)(
                            eolite_jpeg_extend(eolite_jpeg_bits(j, s), s) *
                            (int)j->qt[c->tq][natural]);
                        fprintf(stderr, " %d:%d", natural, block[natural]);
                        k++;"""
assert old in block
block = block.replace(old, new, 1)

old = """                    if (j->eof)
                        return -1;
                    /* Os planos sao alinhados a blocos de 8 px (ver o SOS):"""
new = """                    fprintf(stderr, "\\n");
                    if (j->eof)
                        return -1;
                    /* Os planos sao alinhados a blocos de 8 px (ver o SOS):"""
assert old in block
block = block.replace(old, new, 1)

harness = """/* Gerado por tmp-jpeg-dump.py -- NAO fazer commit deste ficheiro. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>

#define EOLITE_IMAGE_MAX_PIXELS 2000000

""" + block + """
int main(int argc, char **argv)
{
    FILE *in;
    unsigned char *buf;
    long size;
    size_t got;
    uint32_t *pixels = NULL;
    int width = 0, height = 0;

    in = fopen(argv[1], "rb");
    fseek(in, 0, SEEK_END);
    size = ftell(in);
    fseek(in, 0, SEEK_SET);
    buf = (unsigned char *)malloc((size_t)size);
    got = fread(buf, 1, (size_t)size, in);
    fclose(in);
    fprintf(stderr, "resultado=%d\\n",
        eolite_image_decode_jpeg(buf, got, &pixels, &width, &height));
    return 0;
}
"""
OUT.write_text(harness, encoding="utf-8")
print("escrito", OUT, len(harness), "bytes")
