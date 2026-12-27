#!/usr/bin/env python3
"""Bancada do descodificador JPEG do Eolita (so' para ensaio, 2026-12-19).

Tira o bloco eolite_jpeg_* / eolite_image_decode_jpeg do girotron_desktop.c
para um .c autonomo (tmp-jpeg-harness.c) que le um .jpg e escreve um PPM.
Compila-se com o gcc do WSL e ve-se o resultado com _tools/PpmToPng.py.
"""
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / "minix" / "commands" / "girotron" / "girotron_desktop.c"
OUT = HERE / "tmp-jpeg-harness.c"

START = "/*\n * JPEG baseline (2026-12-19, S21)"
END = "/*\n * Abre `item` no visor de imagem"

text = SRC.read_text(encoding="utf-8")
a = text.index(START)
b = text.index(END, a)
block = text[a:b]

harness = """/* Gerado por tmp-jpeg-test.py -- NAO fazer commit deste ficheiro. */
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
    FILE *out;
    unsigned char *buf;
    long size;
    size_t got;
    uint32_t *pixels = NULL;
    int width = 0;
    int height = 0;
    int result;
    int i;

    if (argc < 3) {
        fprintf(stderr, "uso: %s entrada.jpg saida.ppm\\n", argv[0]);
        return 2;
    }
    in = fopen(argv[1], "rb");
    if (in == NULL) {
        fprintf(stderr, "nao abriu %s\\n", argv[1]);
        return 2;
    }
    fseek(in, 0, SEEK_END);
    size = ftell(in);
    fseek(in, 0, SEEK_SET);
    buf = (unsigned char *)malloc((size_t)size);
    got = fread(buf, 1, (size_t)size, in);
    fclose(in);
    result = eolite_image_decode_jpeg(buf, got, &pixels, &width, &height);
    fprintf(stderr, "resultado=%d largura=%d altura=%d\\n",
        result, width, height);
    if (result != 0)
        return 1;
    out = fopen(argv[2], "wb");
    if (out == NULL)
        return 2;
    fprintf(out, "P6\\n%d %d\\n255\\n", width, height);
    for (i = 0; i < width * height; i++) {
        unsigned char rgb[3];
        rgb[0] = (unsigned char)((pixels[i] >> 16) & 0xff);
        rgb[1] = (unsigned char)((pixels[i] >> 8) & 0xff);
        rgb[2] = (unsigned char)(pixels[i] & 0xff);
        fwrite(rgb, 1, 3, out);
    }
    fclose(out);
    free(pixels);
    free(buf);
    return 0;
}
"""
OUT.write_text(harness, encoding="utf-8")
print("escrito", OUT, len(harness), "bytes")
