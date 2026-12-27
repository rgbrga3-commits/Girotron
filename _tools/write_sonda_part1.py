import os

path = 'C:/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron_sonda/sonda.c'

content = '''/*
 * sonda -- aplicativo binario do GiroTron (2026-12-17).
 *
 * Comando sonda do console (e botao SONDA) e o mesmo nome na Shell:
 * /usr/bin/sonda. Le os registos que o arranque, os servicos, os
 * controladores e o proprio desktop ja gravaram em /var/run (mfs, RAM) --
 * incluindo o registo do Gerenciador de Status (/var/run/girotron-status.log)
 * -- e escreve o relatorio no clipboard (/var/run/girotron-clipboard.txt), que
 * o F11 do Eolita grava em sonda.md. Imprime no stdout o inicio do relatorio.
 *
 * E SO LEITURA: nao abre dispositivos de /dev, nao monta volumes, nao manda
 * DIOCFLUSH, nao lanca processos, nao espera (nem sleep nem alarm) e nao fala
 * com servico nenhum.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SONDA_REPORT_MAX 32768
#define SONDA_BUDGET_RESERVE 512
#define SONDA_CHUNK_MAX 1024
#define SONDA_CONSOLE_EXCERPT 900
#define SONDA_CLIPBOARD_PATH "/var/run/girotron-clipboard.txt"
#define SONDA_CLIPBOARD_TMP "/var/run/girotron-clipboard.tmp"
#define SONDA_CLIPBOARD_NAME "sonda.md"
#define SONDA_CLOCK_FORMAT "%d-%m-%Y %H:%M:%S"

static size_t sonda_room;

static void sonda_emit(FILE *report, const char *bytes, size_t length)
{
    if (report == NULL || length == 0 || sonda_room == 0)
        return;
    if (length > sonda_room)
        length = sonda_room;
    fwrite(bytes, 1, length, report);
    sonda_room -= length;
}

static void sonda_line(FILE *report, const char *format, ...)
{
    char chunk[SONDA_CHUNK_MAX];
    va_list arguments;
    int written;

    va_start(arguments, format);
    written = vsnprintf(chunk, sizeof(chunk), format, arguments);
    va_end(arguments);
    if (written <= 0)
        return;
    if ((size_t)written >= sizeof(chunk))
        written = (int)sizeof(chunk) - 1;
    sonda_emit(report, chunk, (size_t)written);
}

static void sonda_stamp(time_t when, char *value, size_t capacity)
{
    struct tm *local;

    if (capacity == 0)
        return;
    value[0] = '\\0';
    if (when == (time_t)-1)
        return;
    local = localtime(&when);
    if (local == NULL)
        return;
    if (strftime(value, capacity, SONDA_CLOCK_FORMAT, local) == 0)
        value[0] = '\\0';
}

static void sonda_age(time_t when, char *value, size_t capacity)
{
    time_t now = time(NULL);
    long seconds;

    if (capacity == 0)
        return;
    value[0] = '\\0';
    if (when == (time_t)-1 || now == (time_t)-1)
        return;
    seconds = (long)(now - when);
    if (seconds < 0)
        seconds = 0;
    if (seconds < 60)
        snprintf(value, capacity, "ha %lds", seconds);
    else if (seconds < 3600)
        snprintf(value, capacity, "ha %ldm%02lds", seconds / 60,
            seconds % 60);
    else
        snprintf(value, capacity, "ha %ldh%02ldm", seconds / 3600,
            (seconds % 3600) / 60);
}

static void sonda_read_small(const char *path, char *value, size_t capacity)
{
    struct stat info;
    ssize_t bytes;
    size_t i;
    int fd;

    if (capacity == 0)
        return;
    value[0] = '\\0';
    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size <= 0)
        return;
    fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0)
        return;
    bytes = read(fd, value, capacity - 1);
    close(fd);
    if (bytes <= 0) {
        value[0] = '\\0';
        return;
    }
    value[bytes] = '\\0';
    for (i = 0; i < (size_t)bytes; i++) {
        unsigned char ch = (unsigned char)value[i];
        if (ch == '\\n' || ch == '\\r') {
            value[i] = '\\0';
            break;
        }
        if (ch < 32 || ch > 126)
            value[i] = '.';
    }
}
'''

with open(path, 'w', encoding='utf-8') as f:
    f.write(content)
print('Part 1 written')
